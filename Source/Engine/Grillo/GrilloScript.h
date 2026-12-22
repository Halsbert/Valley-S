#pragma once

#include "GrilloCore.h"

// El modulador SCRIPT: el original compila la expresión con JavaScript; aquí se traduce antes a una lista de
// operaciones (fuera del hilo de audio) y luego solo se recorre.
namespace valley::grillo
{
    class Script
    {
    public:
        /** Lo que ve la expresión: t segundos, b pulsos, s paso, ph fase del compás, n nota, v fuerza, A y B sus mandos. */
        struct Inputs { double t = 0, b = 0, s = 0, ph = 0, n = 60, v = 0, A = 0, B = 0; };

        /** Devuelve false (y el motivo) si la expresión no se entiende. */
        bool compile (std::string_view expression, std::string& error);
        bool isValid() const                            { return ! ops.empty(); }
        double evaluate (const Inputs&, Random&) const;

        static constexpr int maxStack = 64;

        enum class Op : uint8_t
        {
            number, input, add, sub, mul, div, mod, pow, neg, plus, logicalNot, bitNot,
            less, lessEq, greater, greaterEq, equal, notEqual, bitAnd, bitOr, bitXor, shiftL, shiftR, shiftRU,
            jump, jumpIfFalse, andJump, orJump, pop,
            random, sin, cos, tan, abs, floor, ceil, round, trunc, sign, sqrt, exp, log, log2, tanh, atan, min, max, atan2
        };

        struct Instruction { Op op; double value; int arg; };

    private:
        std::vector<Instruction> ops;
    };
}
