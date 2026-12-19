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
        self.assertIn("if (((g_fp_cmp < 0 || g_fp_cmp == 2))", out)
        self.assertIn("fp_top() = fp_st1();", out)
        self.assertNotIn("/* FPU: fcmovb", out)

    def test_not_below_or_equal_reads_st2(self):
        out = _lift(_insn(0, "fcomi", [_st(0), _st(2)], "st(0), st(2)"),
                    _insn(2, "fcmovnbe", [_st(0), _st(2)], "st(0), st(2)"))
        self.assertIn("(g_fp_cmp == 1)", out)
        self.assertIn("fp_top() = g_fp_stack[(g_fp_top + 2) & 7];", out)

    def test_after_an_integer_compare(self):
        cmp = _insn(0, "cmp", [Operand(type="reg", reg="eax"), Operand(type="reg", reg="ecx")], "eax, ecx")
        out = _lift(cmp, _insn(2, "fcmovnb", [_st(0), _st(1)], "st(0), st(1)"))
        self.assertIn("fp_top() = fp_st1();", out)
        self.assertNotIn("/* FPU: fcmovnb", out)

    def test_without_a_flag_setter_it_is_reported_not_dropped(self):
        out = _lift(_insn(0, "fcmove", [_st(0), _st(1)], "st(0), st(1)"))
        self.assertIn("RECOMP_UNIMPL", out)


# fcomi / fucomi set ZF, PF, CF: greater 0,0,0; less 0,0,1; equal 1,0,0; unordered (NaN) 1,1,1.
# g_fp_cmp is 1, -1, 0, 2 for those (RECOMP_FCMP).
_FLAGS = {1: (0, 0, 0), -1: (0, 0, 1), 0: (1, 0, 0), 2: (1, 1, 1)}
_JCC = {
    "ja": lambda z, p, c: not c and not z, "jae": lambda z, p, c: not c,
    "jb": lambda z, p, c: c, "jbe": lambda z, p, c: c or z,
    "je": lambda z, p, c: z, "jne": lambda z, p, c: not z,
    "jp": lambda z, p, c: p, "jnp": lambda z, p, c: not p,
}


def _eval(expr, cmp):
    py = expr.split("/*")[0].replace("||", " or ").replace("&&", " and ").replace("!=", "<>")
    py = py.replace("!", " not ").replace("<>", "!=")
    return bool(eval(py, {"g_fp_cmp": cmp}))


class FcomiConditionTest(unittest.TestCase):
    def test_every_condition_matches_the_x87_flags_including_nan(self):
        from .lifter import _make_condition
        for jcc, truth in _JCC.items():
            for setter in ("fcomi", "fucomip", "sahf"):
                expr = _make_condition(jcc, setter, [])[0]
                for cmp, (z, p, c) in _FLAGS.items():
                    self.assertEqual(_eval(expr, cmp), bool(truth(z, p, c)),
                                     "%s after %s, g_fp_cmp=%d: %s" % (jcc, setter, cmp, expr))


if __name__ == "__main__":
    unittest.main()
