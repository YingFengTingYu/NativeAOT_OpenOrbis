    // OpenOrbis has no asynchronous thread hijacking. A managed CALL is
    // normally a GC-safe point for hijacking but does not check the trap flag.
    // Insert explicit polls after inlining and loop transformations.
    if (IsNativeAot())
    {
        fgInvalidateDfsTree();
        FlowGraphDfsTree* const dfs = fgComputeDfs();
        BitVecTraits traits = dfs->PostOrderTraits();
        BitVec polls = BitVecOps::MakeEmpty(&traits);
        bool hasManagedCall = false;

        for (unsigned i = 0; i < dfs->GetPostOrderCount(); i++)
        {
            BasicBlock* const block = dfs->GetPostOrder(i);
            if (dfs->HasCycle())
            {
                // Every directed cycle includes a DFS back edge, including
                // irreducible loops, switches and exception continuations.
                block->VisitAllSuccs(this, [&](BasicBlock* succ) {
                    if (dfs->Contains(succ) && dfs->IsAncestor(succ, block))
                    {
                        // CALLFINALLYRET is a pseudo-block with no emitted code.
                        BasicBlock* const site = succ->KindIs(BBJ_CALLFINALLYRET) ? block : succ;
                        BitVecOps::AddElemD(&traits, polls, site->bbPostorderNum);
                    }
                    return BasicBlockVisit::Continue;
                });
            }

            hasManagedCall = hasManagedCall || block->HasFlag(BBF_HAS_JMP);
            if (!hasManagedCall)
            {
                for (Statement* const stmt : block->NonPhiStatements())
                {
                    if ((stmt->GetRootNode()->gtFlags & GTF_CALL) == 0)
                    {
                        continue;
                    }
                    for (GenTree* const tree : stmt->TreeList())
                    {
                        if (tree->OperIs(GT_CALL) && !tree->IsHelperCall() && !tree->AsCall()->IsUnmanaged())
                        {
                            hasManagedCall = true;
                            break;
                        }
                    }
                    if (hasManagedCall)
                    {
                        break;
                    }
                }
            }
        }

        // Cover call-graph cycles including mutually recursive tail calls.
        // A reverse P/Invoke must attach first. Its entry already tests the
        // trap flag and its initial scratch block cannot be a loop header.
        if (hasManagedCall && !opts.IsReversePInvoke())
        {
            BitVecOps::AddElemD(&traits, polls, fgFirstBB->bbPostorderNum);
        }

        for (unsigned i = 0; i < dfs->GetPostOrderCount(); i++)
        {
            if (!BitVecOps::IsMember(&traits, polls, i))
            {
                continue;
            }
            BasicBlock* const block = dfs->GetPostOrder(i);
            noway_assert(!block->KindIs(BBJ_CALLFINALLYRET));
            noway_assert((block != fgFirstBB) || !opts.IsReversePInvoke());
            compCurBB = block;
            // The early poll path places the actual NativeAOT helper after
            // catch arguments and before managed calls. It never splits a
            // handler or moves a return-value expression past a safepoint.
            bool const hadPoll = block->HasFlag(BBF_NEEDS_GCPOLL) != 0;
            block->SetFlags(BBF_NEEDS_GCPOLL);
            fgCreateGCPoll(GCPOLL_CALL, block);
            if (!hadPoll)
            {
                block->RemoveFlags(BBF_NEEDS_GCPOLL);
            }
            result = PhaseStatus::MODIFIED_EVERYTHING;
        }
    }


