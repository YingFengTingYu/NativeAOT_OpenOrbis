    // Orbis has no Unix signal-to-managed exception bridge. Restore explicit
    // checks here, after optimizations have folded many checks into loads but
    // before x64 lowering can contain a load or a nullable dispatch receiver.
    if (m_compiler->IsNativeAot())
    {
        for (GenTree* op = BlockRange().FirstNode(); op != nullptr; op = op->gtNext)
        {
            GenTree** operand = nullptr;
            if (op->OperIsIndir() && !op->OperIs(GT_NULLCHECK) && ((op->gtFlags & GTF_IND_NONFAULTING) == 0))
            {
                operand = &op->AsIndir()->Addr();
            }
            else if (GenTree::OperIsArrMetaData(op->OperGet()))
            {
                operand = &op->AsArrCommon()->ArrRef();
            }
            else if (op->OperIs(GT_INDEX_ADDR) && op->AsIndexAddr()->IsBoundsChecked())
            {
                operand = &op->AsIndexAddr()->Arr();
            }
#ifdef FEATURE_HW_INTRINSICS
            else if (op->OperIs(GT_HWINTRINSIC))
            {
                // Some SSE2 operations (e.g. LoadHigh and StoreHigh) have
                // memory operands without a separate GT_IND / GT_STOREIND.
                GenTreeHWIntrinsic* hw = op->AsHWIntrinsic();
                GenTree* addr = nullptr;
                if (hw->OperIsMemoryLoad(&addr) || hw->OperIsMemoryStore(&addr))
                {
                    for (size_t i = 1; i <= hw->GetOperandCount(); i++)
                    {
                        if (hw->Op(i) == addr)
                        {
                            operand = &hw->Op(i);
                            break;
                        }
                    }
                    noway_assert(operand != nullptr);
                }
            }
#endif
            else if (op->OperIs(GT_CALL))
            {
                GenTreeCall* call = op->AsCall();
                if (call->IsHelperCall(CORINFO_HELP_GVMLOOKUP_FOR_SLOT))
                {
                    // RhpDispatchResolve dereferences its first argument
                    // before the indirect call's own receiver check.
                    operand = &call->gtArgs.GetArgByIndex(0)->NodeRef();
                }
                else if (call->IsVirtualVtable() || call->IsVirtualStub() || call->IsDelegateInvoke())
                {
                    CallArg* receiver = call->IsTailCallViaJitHelper() ? call->gtArgs.GetArgByIndex(0)
                                                                      : call->gtArgs.GetThisArg();
                    noway_assert(receiver != nullptr);
                    operand = &receiver->NodeRef();
                }
            }

            if ((operand == nullptr) || !m_compiler->fgAddrCouldBeNull(*operand))
            {
                continue;
            }

            // Materialize the original address exactly once. Place the check
            // immediately before the consumer, after any other side effects.
            // Keep the final array load adjacent to its length operation.
            LIR::Use use(BlockRange(), operand, op);
            unsigned tmp = use.ReplaceWithLclVar(m_compiler);
            GenTree* checkAddr = m_compiler->gtNewLclvNode(tmp, use.Def()->TypeGet());
            GenTree* check = m_compiler->gtNewNullCheck(checkAddr);
            GenTree* before = GenTree::OperIsArrMetaData(op->OperGet()) ? use.Def() : op;
            BlockRange().InsertBefore(before, checkAddr, check);
        }
    }

