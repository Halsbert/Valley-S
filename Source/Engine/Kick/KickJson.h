#pragma once

// Lector JSON mínimo para el motor de Kickopotamus (sin JUCE: el motor también se compila solo para las pruebas).
// Números como double, igual que en JavaScript.

#include <cstdlib>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace valley::kick::json
{
    struct Value
    {
        enum class Type { null, boolean, number, string, array, object };

        Type type = Type::null;
        bool b = false;
        double num = 0.0;
        std::string str;
        std::vector<Value> arr;
        std::vector<std::pair<std::string, Value>> obj;   // en orden, como en JavaScript

        bool isNull() const     { return type == Type::null; }
        bool isNumber() const   { return type == Type::number; }
        bool isBool() const     { return type == Type::boolean; }
        bool isString() const   { return type == Type::string; }
        bool isArray() const    { return type == Type::array; }
        bool isObject() const   { return type == Type::object; }

        const Value* get (const std::string& key) const
        {
            for (auto& kv : obj)
                if (kv.first == key)
                    return &kv.second;

            return nullptr;
        }

        /** Número o valor por defecto si no está (o no es un número). */
        double numberOr (const std::string& key, double def) const
        {
            auto* v = get (key);
            return v != nullptr && v->isNumber() ? v->num : def;
        }

        bool boolOr (const std::string& key, bool def) const
        {
            auto* v = get (key);
            return v != nullptr && v->isBool() ? v->b : def;
        }

        std::string stringOr (const std::string& key, const std::string& def) const
        {
            auto* v = get (key);
            return v != nullptr && v->isString() ? v->str : def;
        }
    };

    class Parser
    {
    public:
        explicit Parser (const std::string& text)  : s (text) {}

        bool parse (Value& out)
        {
            skip();
            if (! value (out)) return false;
            skip();
            return pos == s.size();
        }

    private:
        const std::string& s;
        size_t pos = 0;
        int depth = 0;

        // Un archivo dañado con miles de corchetes anidados agotaría la pila y cerraría Valley
        static constexpr int maxDepth = 100;

        void skip()  { while (pos < s.size() && (s[pos] == ' ' || s[pos] == '\n' || s[pos] == '\r' || s[pos] == '\t')) ++pos; }

        bool literal (const char* w)
        {
            size_t k = 0;
            while (w[k] != 0) { if (pos + k >= s.size() || s[pos + k] != w[k]) return false; ++k; }
            pos += k;
            return true;
        }

        static void utf8 (std::string& o, unsigned cp)
        {
            if (cp < 0x80) o += (char) cp;
            else if (cp < 0x800) { o += (char) (0xC0 | (cp >> 6)); o += (char) (0x80 | (cp & 0x3F)); }
            else if (cp < 0x10000) { o += (char) (0xE0 | (cp >> 12)); o += (char) (0x80 | ((cp >> 6) & 0x3F)); o += (char) (0x80 | (cp & 0x3F)); }
            else { o += (char) (0xF0 | (cp >> 18)); o += (char) (0x80 | ((cp >> 12) & 0x3F)); o += (char) (0x80 | ((cp >> 6) & 0x3F)); o += (char) (0x80 | (cp & 0x3F)); }
        }

        bool hex4 (unsigned& cp)
        {
            if (pos + 4 > s.size()) return false;
            cp = 0;
            for (int k = 0; k < 4; ++k)
            {
                const char c = s[pos++];
                cp <<= 4;
                if (c >= '0' && c <= '9') cp |= (unsigned) (c - '0');
                else if (c >= 'a' && c <= 'f') cp |= (unsigned) (c - 'a' + 10);
                else if (c >= 'A' && c <= 'F') cp |= (unsigned) (c - 'A' + 10);
                else return false;
            }
            return true;
        }

        bool string (std::string& o)
        {
            if (s[pos] != '"') return false;
            ++pos;
            while (pos < s.size())
            {
                const char c = s[pos++];
                if (c == '"') return true;
                if (c != '\\') { o += c; continue; }
                if (pos >= s.size()) return false;
                const char e = s[pos++];
                switch (e)
                {
                    case '"': o += '"'; break;
                    case '\\': o += '\\'; break;
                    case '/': o += '/'; break;
                    case 'b': o += '\b'; break;
                    case 'f': o += '\f'; break;
                    case 'n': o += '\n'; break;
                    case 'r': o += '\r'; break;
                    case 't': o += '\t'; break;
                    case 'u':
                    {
                        unsigned cp = 0;
                        if (! hex4 (cp)) return false;
                        if (cp >= 0xD800 && cp < 0xDC00 && pos + 6 <= s.size() && s[pos] == '\\' && s[pos + 1] == 'u')
                        {
                            pos += 2;
                            unsigned lo = 0;
                            if (! hex4 (lo)) return false;
                            cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                        }
                        utf8 (o, cp);
                        break;
                    }
                    default: return false;
                }
            }
            return false;
        }

        bool value (Value& v)
        {
            if (depth >= maxDepth) return false;
            ++depth;
            const bool ok = anyValue (v);
            --depth;
            return ok;
        }

        bool anyValue (Value& v)
        {
            if (pos >= s.size()) return false;
            const char c = s[pos];

            if (c == '{')
            {
                v.type = Value::Type::object;
                ++pos; skip();
                if (pos < s.size() && s[pos] == '}') { ++pos; return true; }
                for (;;)
                {
                    skip();
                    std::string k;
                    if (pos >= s.size() || ! string (k)) return false;
                    skip();
                    if (pos >= s.size() || s[pos] != ':') return false;
                    ++pos; skip();
                    Value x;
                    if (! value (x)) return false;
                    v.obj.emplace_back (std::move (k), std::move (x));
                    skip();
                    if (pos < s.size() && s[pos] == ',') { ++pos; continue; }
                    if (pos < s.size() && s[pos] == '}') { ++pos; return true; }
                    return false;
                }
            }

            if (c == '[')
            {
                v.type = Value::Type::array;
                ++pos; skip();
                if (pos < s.size() && s[pos] == ']') { ++pos; return true; }
                for (;;)
                {
                    skip();
                    Value x;
                    if (! value (x)) return false;
                    v.arr.push_back (std::move (x));
                    skip();
                    if (pos < s.size() && s[pos] == ',') { ++pos; continue; }
                    if (pos < s.size() && s[pos] == ']') { ++pos; return true; }
                    return false;
                }
            }

            if (c == '"') { v.type = Value::Type::string; return string (v.str); }
            if (literal ("true"))  { v.type = Value::Type::boolean; v.b = true; return true; }
            if (literal ("false")) { v.type = Value::Type::boolean; v.b = false; return true; }
            if (literal ("null"))  { v.type = Value::Type::null; return true; }

            // Número: strtod da el mismo double que JavaScript, pero también admite «nan», «inf» y «0x10», que no son JSON
            const char* start = s.c_str() + pos;
            char* end = nullptr;
            const double d = std::strtod (start, &end);
            const size_t last = s.find_first_not_of ("+-.0123456789eE", pos);
            if (end == start || *start == '+' || *start == '.' || end > s.c_str() + (last == std::string::npos ? s.size() : last)) return false;
            pos += (size_t) (end - start);
            v.type = Value::Type::number;
            v.num = d;
            return true;
        }
    };

    inline bool parse (const std::string& text, Value& out)
    {
        Parser p (text);
        return p.parse (out);
    }
}
