#include "GrilloScript.h"

#include <cctype>
#include <stdexcept>

namespace valley::grillo
{
namespace
{
    using Op = Script::Op;

    int32_t toInt32 (double x)
    {
        if (! std::isfinite (x)) return 0;
        const double d = std::fmod (std::trunc (x), 4294967296.0);
        return (int32_t) (uint32_t) (d < 0 ? d + 4294967296.0 : d);
    }

    struct Function { const char* name; Op op; int args; };   // args -1: dos o más (min, max)

    constexpr Function functions[] =
    {
        { "rnd", Op::random, 0 }, { "random", Op::random, 0 }, { "sin", Op::sin, 1 }, { "cos", Op::cos, 1 }, { "tan", Op::tan, 1 }, { "abs", Op::abs, 1 },
        { "floor", Op::floor, 1 }, { "ceil", Op::ceil, 1 }, { "round", Op::round, 1 }, { "trunc", Op::trunc, 1 }, { "sign", Op::sign, 1 }, { "sqrt", Op::sqrt, 1 },
        { "exp", Op::exp, 1 }, { "log", Op::log, 1 }, { "log2", Op::log2, 1 }, { "tanh", Op::tanh, 1 }, { "atan", Op::atan, 1 }, { "atan2", Op::atan2, 2 },
        { "pow", Op::pow, 2 }, { "min", Op::min, -1 }, { "max", Op::max, -1 }
    };

    // En el original estas se usan sin «Math.»; las demás, con él
    constexpr const char* plainFunctions[] = { "rnd", "sin", "cos", "abs", "min", "max", "floor", "pow", "tanh" };
    constexpr const char* inputNames[] = { "t", "b", "s", "ph", "n", "v", "A", "B" };

    /** Analizador descendente con las prioridades de JavaScript. */
    class Parser
    {
    public:
        Parser (std::string_view e, std::vector<Script::Instruction>& o)  : src (e), out (o) {}

        void run()
        {
            conditional();
            skip();
            if (pos < src.size()) fail ("sobra «" + std::string (src.substr (pos, 8)) + "»");
        }

    private:
        std::string_view src;
        std::vector<Script::Instruction>& out;
        size_t pos = 0;
        int depth = 0, nesting = 0;

        [[noreturn]] static void fail (const std::string& why)  { throw std::runtime_error (why); }

        void emit (Op op, double value = 0, int arg = 0)         { out.push_back ({ op, value, arg }); if (out.size() > 4096) fail ("expresión demasiado larga"); }
        void push()                                              { if (++depth > Script::maxStack) fail ("expresión demasiado complicada"); }
        void drop()                                              { --depth; }

        void skip()                                              { while (pos < src.size() && std::isspace ((unsigned char) src[pos])) ++pos; }

        bool take (std::string_view s)
        {
            skip();
            if (src.substr (pos, s.size()) != s) return false;
            pos += s.size();
            return true;
        }

        /** Un operador que no sea el principio de otro más largo. */
        bool takeOp (std::string_view s, std::string_view notFollowedBy)
        {
            skip();
            if (src.substr (pos, s.size()) != s) return false;
            if (pos + s.size() < src.size() && notFollowedBy.find (src[pos + s.size()]) != std::string_view::npos) return false;
            pos += s.size();
            return true;
        }

        struct Nest { Parser& p; explicit Nest (Parser& q) : p (q) { if (++p.nesting > 100) fail ("demasiados paréntesis"); } ~Nest() { --p.nesting; } };

        void conditional()
        {
            const Nest nest (*this);
            logicalOr();
            if (! take ("?")) return;

            const auto test = out.size();
            emit (Op::jumpIfFalse); drop();
            conditional(); drop();
            if (! take (":")) fail ("falta «:»");
            const auto end = out.size();
            emit (Op::jump);
            out[test].arg = (int) out.size();
            conditional();
            out[end].arg = (int) out.size();
        }

        void logicalOr()
        {
            logicalAnd();
            while (take ("||")) { const auto j = out.size(); emit (Op::orJump); drop(); logicalAnd(); out[j].arg = (int) out.size(); }
        }

        void logicalAnd()
        {
            bitOr();
            while (take ("&&")) { const auto j = out.size(); emit (Op::andJump); drop(); bitOr(); out[j].arg = (int) out.size(); }
        }

        void bitOr()   { bitXor(); while (takeOp ("|", "|")) { bitXor(); emit (Op::bitOr); drop(); } }
        void bitXor()  { bitAnd(); while (take ("^"))        { bitAnd(); emit (Op::bitXor); drop(); } }
        void bitAnd()  { equality(); while (takeOp ("&", "&")) { equality(); emit (Op::bitAnd); drop(); } }

        void equality()
        {
            relational();
            for (;;)
            {
                if (take ("===") || take ("=="))      { relational(); emit (Op::equal); drop(); }
                else if (take ("!==") || take ("!=")) { relational(); emit (Op::notEqual); drop(); }
                else return;
            }
        }

        void relational()
        {
            shift();
            for (;;)
            {
                if (take ("<="))               { shift(); emit (Op::lessEq); drop(); }
                else if (take (">="))          { shift(); emit (Op::greaterEq); drop(); }
                else if (takeOp ("<", "<"))    { shift(); emit (Op::less); drop(); }
                else if (takeOp (">", ">"))    { shift(); emit (Op::greater); drop(); }
                else return;
            }
        }

        void shift()
        {
            additive();
            for (;;)
            {
                if (take (">>>"))      { additive(); emit (Op::shiftRU); drop(); }
                else if (take (">>"))  { additive(); emit (Op::shiftR); drop(); }
                else if (take ("<<"))  { additive(); emit (Op::shiftL); drop(); }
                else return;
            }
        }

        void additive()
        {
            multiplicative();
            for (;;)
            {
                if (take ("+"))       { multiplicative(); emit (Op::add); drop(); }
                else if (take ("-"))  { multiplicative(); emit (Op::sub); drop(); }
                else return;
            }
        }

        void multiplicative()
        {
            unary();
            for (;;)
            {
                if (takeOp ("*", "*"))  { unary(); emit (Op::mul); drop(); }
                else if (take ("/"))    { unary(); emit (Op::div); drop(); }
                else if (take ("%"))    { unary(); emit (Op::mod); drop(); }
                else return;
            }
        }

        /** Devuelve si lo último ha sido una potencia sin paréntesis: JavaScript no admite «-x ** 2». */
        bool unary()
        {
            const Nest nest (*this);
            const Op op = take ("-") ? Op::neg : take ("+") ? Op::plus : take ("!") ? Op::logicalNot : take ("~") ? Op::bitNot : Op::number;
            if (op == Op::number) return power();

            if (unary()) fail ("pon paréntesis antes de «**»");
            emit (op);
            return false;
        }

        bool power()
        {
            primary();
            if (! take ("**")) return false;
            unary();
            emit (Op::pow); drop();
            return true;
        }

        std::string identifier()
        {
            skip();
            const auto start = pos;
            while (pos < src.size() && (std::isalnum ((unsigned char) src[pos]) || src[pos] == '_' || src[pos] == '$')) ++pos;
            return std::string (src.substr (start, pos - start));
        }

        void primary()
        {
            skip();
            if (pos >= src.size()) fail ("la expresión está incompleta");
            const char ch = src[pos];

            if (ch == '(')
            {
                ++pos; conditional();
                if (! take (")")) fail ("falta «)»");
                return;
            }

            if (std::isdigit ((unsigned char) ch) || ch == '.')
            {
                const std::string text (src.substr (pos, 64));
                char* end = nullptr;
                const double x = std::strtod (text.c_str(), &end);
                if (end == text.c_str()) fail ("número mal escrito");
                pos += (size_t) (end - text.c_str());
                if (pos < src.size() && (std::isalpha ((unsigned char) src[pos]) || src[pos] == '_')) fail ("número mal escrito");
                emit (Op::number, x); push();
                return;
            }

            if (! std::isalpha ((unsigned char) ch) && ch != '_') fail (std::string ("no entiendo «") + ch + "»");

            auto name = identifier();
            const bool viaMath = name == "Math";
            if (viaMath) { if (! take (".")) fail ("falta la función de Math"); name = identifier(); }

            if (! viaMath)
                for (int i = 0; i < 8; ++i)
                    if (name == inputNames[i]) { emit (Op::input, 0, i); push(); return; }

            if (name == "PI")                   { emit (Op::number, PI); push(); return; }
            if (viaMath && name == "E")         { emit (Op::number, 2.718281828459045); push(); return; }
            if (viaMath && name == "SQRT2")     { emit (Op::number, ROOT2); push(); return; }
            if (! viaMath && name == "true")    { emit (Op::number, 1); push(); return; }
            if (! viaMath && name == "false")   { emit (Op::number, 0); push(); return; }

            for (auto& f : functions)
            {
                if (name != f.name) continue;

                if (! viaMath)
                {
                    bool plain = false;
                    for (auto* p : plainFunctions) plain = plain || name == p;
                    if (! plain) break;
                }

                if (! take ("(")) fail ("falta «(» después de " + name);
                call (f, name);
                return;
            }

            fail ("no conozco «" + name + "»");
        }

        void call (const Function& f, const std::string& name)
        {
            int n = 0;

            if (! take (")"))
            {
                do { conditional(); ++n; } while (take (","));
                if (! take (")")) fail ("falta «)» después de " + name);
            }

            if (f.args < 0)
            {
                if (n == 0) { emit (Op::number, f.op == Op::min ? INFINITY : -INFINITY); push(); return; }
                for (int i = 1; i < n; ++i) { emit (f.op); drop(); }
                return;
            }

            if (n < f.args) fail ("a " + name + " le faltan datos");
            for (int i = f.args; i < n; ++i) { emit (Op::pop); drop(); }   // JavaScript no hace caso de los que sobran
            emit (f.op);
            for (int i = 1; i < f.args; ++i) drop();
            if (f.args == 0) push();
        }
    };
}

bool Script::compile (std::string_view expression, std::string& error)
{
    ops.clear();
    error.clear();
    std::vector<Instruction> list;

    try
    {
        bool blank = true;
        for (char ch : expression) blank = blank && std::isspace ((unsigned char) ch);
        Parser (blank ? std::string_view ("0") : expression, list).run();
    }
    catch (const std::exception& e)
    {
        error = e.what();
        return false;
    }

    ops = std::move (list);
    return true;
}

double Script::evaluate (const Inputs& in, Random& rng) const
{
    double st[maxStack + 2];
    int n = 0;
    const double inputs[] = { in.t, in.b, in.s, in.ph, in.n, in.v, in.A, in.B };
    const auto truthy = [] (double x) { return x != 0 && ! std::isnan (x); };

    for (size_t i = 0; i < ops.size(); ++i)
    {
        const auto& o = ops[i];
        double& a = st[n > 1 ? n - 2 : 0];              // penúltimo
        double& b = st[n > 0 ? n - 1 : 0];              // último

        switch (o.op)
        {
            case Op::number:      st[n++] = o.value; break;
            case Op::input:       st[n++] = inputs[o.arg]; break;
            case Op::random:      st[n++] = rng.next(); break;
            case Op::pop:         --n; break;
            case Op::add:         a = a + b; --n; break;
            case Op::sub:         a = a - b; --n; break;
            case Op::mul:         a = a * b; --n; break;
            case Op::div:         a = a / b; --n; break;
            case Op::mod:         a = std::fmod (a, b); --n; break;
            case Op::pow:         a = std::pow (a, b); --n; break;
            case Op::less:        a = a < b ? 1 : 0; --n; break;
            case Op::lessEq:      a = a <= b ? 1 : 0; --n; break;
            case Op::greater:     a = a > b ? 1 : 0; --n; break;
            case Op::greaterEq:   a = a >= b ? 1 : 0; --n; break;
            case Op::equal:       a = a == b ? 1 : 0; --n; break;
            case Op::notEqual:    a = a != b ? 1 : 0; --n; break;
            case Op::bitAnd:      a = toInt32 (a) & toInt32 (b); --n; break;
            case Op::bitOr:       a = toInt32 (a) | toInt32 (b); --n; break;
            case Op::bitXor:      a = toInt32 (a) ^ toInt32 (b); --n; break;
            case Op::shiftL:      a = (int32_t) ((uint32_t) toInt32 (a) << (toInt32 (b) & 31)); --n; break;
            case Op::shiftR:      a = toInt32 (a) >> (toInt32 (b) & 31); --n; break;
            case Op::shiftRU:     a = (uint32_t) toInt32 (a) >> (toInt32 (b) & 31); --n; break;
            case Op::min:         a = std::isnan (a) || std::isnan (b) ? NAN : jmin (a, b); --n; break;
            case Op::max:         a = std::isnan (a) || std::isnan (b) ? NAN : jmax (a, b); --n; break;
            case Op::atan2:       a = std::atan2 (a, b); --n; break;
            case Op::neg:         b = -b; break;
            case Op::plus:        break;
            case Op::logicalNot:  b = truthy (b) ? 0 : 1; break;
            case Op::bitNot:      b = ~toInt32 (b); break;
            case Op::sin:         b = std::sin (b); break;
            case Op::cos:         b = std::cos (b); break;
            case Op::tan:         b = std::tan (b); break;
            case Op::abs:         b = std::abs (b); break;
            case Op::floor:       b = std::floor (b); break;
            case Op::ceil:        b = std::ceil (b); break;
            case Op::round:       b = jsRound (b); break;
            case Op::trunc:       b = std::trunc (b); break;
            case Op::sign:        b = b > 0 ? 1 : b < 0 ? -1 : b; break;
            case Op::sqrt:        b = std::sqrt (b); break;
            case Op::exp:         b = std::exp (b); break;
            case Op::log:         b = std::log (b); break;
            case Op::log2:        b = std::log2 (b); break;
            case Op::tanh:        b = std::tanh (b); break;
            case Op::atan:        b = std::atan (b); break;
            case Op::jump:        i = (size_t) o.arg - 1; break;
            case Op::jumpIfFalse: --n; if (! truthy (st[n])) i = (size_t) o.arg - 1; break;
            case Op::andJump:     if (! truthy (b)) i = (size_t) o.arg - 1; else --n; break;
            case Op::orJump:      if (truthy (b)) i = (size_t) o.arg - 1; else --n; break;
        }
    }

    return n > 0 ? st[0] : 0;
}
}
