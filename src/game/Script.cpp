#include "game/Script.h"

#include <cctype>
#include <cstdlib>

namespace skald {
namespace script {

namespace {

// string.Split de C#: todas las piezas, incluidas las vacías.
std::vector<std::string> split(const std::string& s, const std::string& sep) {
    std::vector<std::string> out;
    size_t start = 0;
    while (true) {
        const size_t p = s.find(sep, start);
        if (p == std::string::npos) {
            out.push_back(s.substr(start));
            return out;
        }
        out.push_back(s.substr(start, p - start));
        start = p + sep.size();
    }
}

std::string upper(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

bool contains(const std::string& s, const char* what) { return s.find(what) != std::string::npos; }

std::string replaceAll(std::string s, const std::string& from, const std::string& to) {
    size_t p = 0;
    while ((p = s.find(from, p)) != std::string::npos) {
        s.replace(p, from.size(), to);
        p += to.size();
    }
    return s;
}

// int.Parse de C#: admite espacios alrededor y signo; si no es un número, falla.
bool parseInt(const std::string& s, long& out) {
    const char* begin = s.c_str();
    char* end = nullptr;
    out = std::strtol(begin, &end, 10);
    if (end == begin) return false;
    while (*end == ' ' || *end == '\t') ++end;
    return *end == '\0';
}

std::string callFunctionFromString(ScriptHost& host, const std::string& function, ScriptCaller* caller) {
    // parseParameters / parseFunctionName: solo cuenta lo que hay entre el primer y el segundo '|'.
    std::vector<std::string> args;
    bool hasArgs = false;
    std::string name = function;
    const size_t bar = function.find('|');
    if (bar != std::string::npos) {
        hasArgs = true;
        name = function.substr(0, bar);
        const std::string params = split(function, "|")[1];
        for (const std::string& p : split(params, ";")) args.push_back(processString(host, p));
    }
    std::string result;
    if (!host.callScriptMethod(name, args, hasArgs, caller, result)) return "";
    return result;
}

// TextParser.resolveParenthesis: quita los paréntesis (splitRandom no hace nada en el original).
std::string resolveParenthesisText(const std::string& in) {
    std::string input = in;
    if (input.empty()) return "";
    if (input.find(')') == std::string::npos && input.find('/') == std::string::npos) return input;
    size_t num = 1;
    std::string sb;
    while (num < input.size() && input[num] != ')') {
        if (input[num] == '(') {
            const std::string text = resolveParenthesisText(input.substr(num));
            input = input.substr(0, num) + text;
        } else {
            sb += input[num];
            ++num;
        }
    }
    if (num >= input.size()) return sb;  // paréntesis sin cerrar: el original fallaría aquí
    return sb + input.substr(num + 1);
}

std::string cleanString(std::string input) {
    input = replaceAll(input, "\t", "");
    while (input.find("  ") != std::string::npos && input.find("  ") > 0) input = replaceAll(input, "  ", " ");
    while (input.size() > 2 && input.find('\n') == input.size() - 3) input = input.substr(0, input.size() - 3);
    return input;
}

std::string parseVariable(ScriptHost& host, const std::string& input) {
    if (input.empty()) return "";
    for (size_t i = 0; i < input.size(); ++i) {
        if (!std::isalnum(static_cast<unsigned char>(input[i]))) {
            return host.scriptVariable(input.substr(0, i)) + input.substr(i);
        }
    }
    return host.scriptVariable(input);
}

bool evaluateExpression(ScriptHost& host, const std::string& expression, ScriptCaller* caller);

bool testGreaterThan(const std::string& a, const std::string& b) {
    long x = 0, y = 0;
    if (!parseInt(a, x) || !parseInt(b, y)) return false;
    return x > y;
}

// LogicParser.resolveParenthesis: cada grupo entre paréntesis se evalúa y queda como "True" o "False".
std::string resolveParenthesisLogic(ScriptHost& host, const std::string& in, ScriptCaller* caller) {
    std::string input = in;
    if (input.empty()) return "";
    if (input.find(')') == std::string::npos) return input;
    size_t num = 1;
    std::string sb;
    while (num < input.size() && input[num] != ')') {
        if (input[num] == '(') {
            const std::string text = resolveParenthesisLogic(host, input.substr(num), caller);
            input = input.substr(0, num) + text;
        } else {
            sb += input[num];
            ++num;
        }
    }
    std::string value = resolveCurlyBraces(host, sb, caller);
    value = parseVariables(host, value);
    value = evaluateExpression(host, value, caller) ? "True" : "False";
    if (num >= input.size()) return value;
    return value + input.substr(num + 1);
}

bool evaluateExpression(ScriptHost& host, const std::string& in, ScriptCaller* caller) {
    if (isTrue(in)) return true;
    const std::string expression = resolveParenthesisLogic(host, in, caller);
    if (isTrue(expression)) return true;
    // Las piezas no se recortan: en el original Trim() no tiene efecto (descarta el resultado).
    if (contains(expression, "&&")) {
        for (const std::string& part : split(expression, "&&")) {
            if (!isTrue(part)) return false;
        }
        return true;
    }
    if (contains(expression, "||")) {
        for (const std::string& part : split(expression, "||")) {
            if (isTrue(part)) return true;
        }
        return false;
    }
    if (contains(expression, "==")) {
        const auto parts = split(expression, "==");
        return parts.size() >= 2 && parts[0] == parts[1];
    }
    if (contains(expression, "!=")) {
        const auto parts = split(expression, "!=");
        return parts.size() >= 2 && parts[0] != parts[1];
    }
    if (contains(expression, ">")) {
        const auto parts = split(expression, ">");
        return parts.size() >= 2 && testGreaterThan(parts[0], parts[1]);
    }
    if (contains(expression, "<")) {
        const auto parts = split(expression, "<");
        return parts.size() >= 2 && testGreaterThan(parts[1], parts[0]);
    }
    return false;
}

std::string parseExpressions(ScriptHost& host, const std::string& input, ScriptCaller* caller) {
    if (!contains(input, "#IF")) return input;
    const auto endParts = split(input, "#END");
    const std::string after = endParts.size() > 1 ? endParts[1] : "";
    const std::string condition = split(split(input, "#IF")[1], "#")[0];
    std::string thenText, elseText;
    if (contains(input, "#THEN")) thenText = split(split(input, "#THEN")[1], "#")[0];
    if (contains(input, "#ELSE")) elseText = split(split(input, "#ELSE")[1], "#")[0];
    std::string result;
    if (thenText.empty() && elseText.empty()) {
        result = evaluateExpression(host, condition, caller) ? "True" : "False";
    } else if (evaluateExpression(host, condition, caller)) {
        result = thenText.empty() ? "" : processString(host, thenText, caller);
    } else {
        result = elseText.empty() ? "" : processString(host, elseText, caller);
    }
    return result + after;
}

std::string parseCode(ScriptHost& host, const std::string& input, ScriptCaller* caller) {
    if (input.empty()) return "";
    if (input.find('#') == std::string::npos) return input;
    const auto parts = split(input, "#IF");
    std::string out = parts[0];
    for (size_t i = 1; i < parts.size(); ++i) out += parseExpressions(host, "#IF" + parts[i], caller);
    return out;
}

}  // namespace

bool isTrue(const std::string& term) { return upper(term) == "TRUE"; }

std::string parseVariables(ScriptHost& host, const std::string& input) {
    if (input.find('$') == std::string::npos) return input;
    const auto parts = split(input, "$");
    std::string out;
    size_t i = 0;
    if (input[0] != '$') {
        out += parts[0];
        i = 1;
    }
    for (; i < parts.size(); ++i) out += parseVariable(host, parts[i]);
    return out;
}

std::string resolveCurlyBraces(ScriptHost& host, const std::string& input, ScriptCaller* caller) {
    const auto parts = split(input, "{");
    if (parts.size() == 1) return input;
    std::string text;
    for (const std::string& part : parts) {
        if (part.find('}') == std::string::npos) {
            text += part;
            continue;
        }
        const auto pieces = split(part, "}");  // como el original, solo cuentan las dos primeras piezas
        text += callFunctionFromString(host, parseVariables(host, pieces[0]), caller);
        if (pieces.size() > 1) text += pieces[1];
    }
    return text;
}

std::string processString(ScriptHost& host, const std::string& in, ScriptCaller* caller) {
    if (in.empty()) return "";
    std::string input = parseCode(host, in, caller);
    input = resolveCurlyBraces(host, input, caller);
    if (input.find('(') != std::string::npos || input.find('/') != std::string::npos) {
        input = resolveParenthesisText("(" + input + ")");
    }
    input = parseVariables(host, input);
    return cleanString(input);
}

}  // namespace script
}  // namespace skald
