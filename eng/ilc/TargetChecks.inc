            if (string.Equals(Get(_command.TargetOS), "openorbis", StringComparison.OrdinalIgnoreCase))
            {
                if (targetArchitecture != TargetArchitecture.X64)
                    throw new CommandLineException("OpenOrbis requires --targetarch:x64.");
                if (Get(_command.InstructionSet) != "base,-optimistic" ||
                    Get(_command.MaxVectorTBitWidth) != 128 || !Get(_command.NoInlineTls))
                    throw new CommandLineException("OpenOrbis requires --instruction-set:base,-optimistic --max-vectort-bitwidth:128 --noinlinetls.");
            }
