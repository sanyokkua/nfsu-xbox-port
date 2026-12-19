# SPDX-License-Identifier: MIT
"""fcmovcc st(0), st(i): copy st(i) into st(0) when the EFLAGS condition holds.

It used to fall through to the FPU fallback, a comment: the move never happened. FlatOut (Xbox) has 22 of them
(fcmovb, fcmovnb, fcmovnbe) in its float min/max code, mostly after fcomi.
"""
import unittest

from .disasm import BasicBlock, Instruction, Operand
from .lifter import Lifter, lift_basic_block


def _st(i):
    return Operand(type="reg", reg="st(%d)" % i)


def _insn(addr, mnemonic, ops, op_str=""):
    insn = Instruction(addr, 2, mnemonic, op_str, "dbf1")
    insn.operands = ops
    return insn


def _lift(*insns):
    lifted, _ = lift_basic_block(Lifter(), BasicBlock(start=0, instructions=list(insns)))
    return "\n".join(lifted)


class FcmovTest(unittest.TestCase):
    def test_after_fcomi_moves_on_the_compare(self):
        out = _lift(_insn(0, "fcomi", [_st(0), _st(1)], "st(0), st(1)"),
                    _insn(2, "fcmovb", [_st(0), _st(1)], "st(0), st(1)"))
        self.assertIn("if ((g_fp_cmp < 0)", out)
        self.assertIn("fp_top() = fp_st1();", out)
        self.assertNotIn("/* FPU: fcmovb", out)

    def test_not_below_or_equal_reads_st2(self):
        out = _lift(_insn(0, "fcomi", [_st(0), _st(2)], "st(0), st(2)"),
                    _insn(2, "fcmovnbe", [_st(0), _st(2)], "st(0), st(2)"))
        self.assertIn("(g_fp_cmp > 0)", out)
        self.assertIn("fp_top() = g_fp_stack[(g_fp_top + 2) & 7];", out)

    def test_after_an_integer_compare(self):
        cmp = _insn(0, "cmp", [Operand(type="reg", reg="eax"), Operand(type="reg", reg="ecx")], "eax, ecx")
        out = _lift(cmp, _insn(2, "fcmovnb", [_st(0), _st(1)], "st(0), st(1)"))
        self.assertIn("fp_top() = fp_st1();", out)
        self.assertNotIn("/* FPU: fcmovnb", out)

    def test_without_a_flag_setter_it_is_reported_not_dropped(self):
        out = _lift(_insn(0, "fcmove", [_st(0), _st(1)], "st(0), st(1)"))
        self.assertIn("RECOMP_UNIMPL", out)


if __name__ == "__main__":
    unittest.main()
