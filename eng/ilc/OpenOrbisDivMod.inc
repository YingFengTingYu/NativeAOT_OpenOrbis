    // Avoid a signal round trip for ordinary C# division. The platform PAL
    // also handles hardware faults in raw integer division intrinsics.
    // The divisor stays in a register so that a volatile memory operand
    // cannot change between this check and the actual idiv/div instruction.
    noway_assert(divisor->isUsedFromReg());
    const regNumber rhs = divisor->GetRegNum();
    const ExceptionSetFlags exceptions = treeNode->OperExceptions(m_compiler);
    if ((exceptions & ExceptionSetFlags::DivideByZeroException) != ExceptionSetFlags::None)
    {
        emit->emitIns_R_R(INS_test, size, rhs, rhs);
        genJumpToThrowHlpBlk(EJ_je, SCK_DIV_BY_ZERO);
    }

    if ((exceptions & ExceptionSetFlags::ArithmeticException) != ExceptionSetFlags::None)
    {
        // Signed MinValue / -1 and MinValue % -1 both overflow. NEG sets
        // OF only for MinValue, for either operand width. Use RDX, already
        // killed by DIV and reinitialized below, and preserve the dividend.
        BasicBlock* const valid = genCreateTempLabel();
        emit->emitIns_R_I(INS_cmp, size, rhs, -1);
        inst_JMP(EJ_jne, valid);
        inst_Mov(targetType, REG_RDX, REG_RAX, /* canSkip */ false);
        gcInfo.gcMarkRegSetNpt(RBM_RDX);
        emit->emitIns_R(INS_neg, size, REG_RDX);
        genJumpToThrowHlpBlk(EJ_jo, SCK_OVERFLOW);
        genDefineTempLabel(valid);
    }

