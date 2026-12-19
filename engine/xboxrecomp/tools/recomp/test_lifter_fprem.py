# SPDX-License-Identifier: MIT
"""fprem / fprem1 must clear C2 ("reduction complete") and set C0/C3/C1 from the quotient.

The C library's fmod loops `fprem; fnstsw ax; sahf; jp again` until C2 is clear. The lift did the
remainder but left the status from the last compare, so after a compare with a NaN (unordered: C2 and
PF set) the loop never ended. Found in FlatOut 2 (Xbox) while chasing its stunt hang (a NaN input).
"""
import unittest

from .disasm import BasicBlock, Instruction, Operand
from .lifter import Lifter, lift_basic_block


def _insn(addr, mnemonic, ops=(), op_str=""):
    insn = Instruction(addr, 2, mnemonic, op_str, "d9f8")
    insn.operands = list(ops)
    return insn


def _lift(*insns):
    lifted, _ = lift_basic_block(Lifter(), BasicBlock(start=0, instructions=list(insns)))
    return "\n".join(lifted)


class FpremTest(unittest.TestCase):
    def test_fprem_sets_status_complete(self):
        out = _lift(_insn(0, "fprem"))
        self.assertIn("recomp_fprem(", out)
        self.assertIn("g_fp_cmp = 1;", out)   # sahf after it: PF (C2) clear, so `jp` falls through

    def test_fprem1_rounds_to_nearest(self):
        out = _lift(_insn(0, "fprem1"))
        self.assertIn("recomp_fprem(", out)
        self.assertIn(", 1)", out)

    def test_loop_after_unordered_compare_ends(self):
        # fucompp (NaN -> g_fp_cmp = 2), then fmod's fprem loop: jp must test the fprem's status.
        out = _lift(_insn(0, "fucompp"), _insn(2, "fprem"), _insn(4, "fnstsw", [Operand(type="reg", reg="ax")], "ax"),
                    _insn(6, "sahf"))
        self.assertLess(out.index("g_fp_cmp = 2") if "g_fp_cmp = 2" in out else -1, out.index("g_fp_cmp = 1;"))


if __name__ == "__main__":
    unittest.main()
