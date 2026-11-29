#include "JsonLite.h"
#include <cctype>
#include <cstdlib>

namespace {

class JsonParser {
public:
    explicit JsonParser(const std::string& src) : s_(src), pos_(0) {}

    bool parseRoot(std::vector<ShellCheckIssue>& outIssues, std::string& outError) {
        skipWs();
        if (!consume('{')) {
            outError = "JSON invalido: esperado '{' na raiz.";
            return false;
        }
        skipWs();
        if (consume('}')) {
            return true;
        }

        while (true) {
            std::string key;
            if (!parseString(key)) {
                outError = "JSON invalido: chave esperada.";
                return false;
            }
            skipWs();
            if (!consume(':')) {
                outError = "JSON invalido: ':' esperado.";
                return false;
            }
            skipWs();

            if (key == "comments") {
                if (!parseCommentsArray(outIssues, outError)) {
                    return false;
                }
            } else {
                if (!skipValue()) {
                    outError = "JSON invalido ao ignorar campo.";
                    return false;
                }
            }

            skipWs();
            if (consume('}')) {
                return true;
            }
            if (!consume(',')) {
                outError = "JSON invalido: ',' ou '}' esperado.";
                return false;
            }
            skipWs();
        }
    }

private:
    const std::string& s_;
    size_t pos_;

    void skipWs() {
        while (pos_ < s_.size() && std::isspace(static_cast<unsigned char>(s_[pos_]))) {
            ++pos_;
        }
    }

    bool consume(char c) {
        if (pos_ < s_.size() && s_[pos_] == c) {
            ++pos_;
            return true;
        }
        return false;
    }

    static void appendUtf8(std::string& out, unsigned int cp) {
        if (cp <= 0x7F) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FF) {
            out.push_back(static_cast<char>(0xC0 | ((cp >> 6) & 0x1F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp <= 0xFFFF) {
            out.push_back(static_cast<char>(0xE0 | ((cp >> 12) & 0x0F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | ((cp >> 18) & 0x07)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }

    bool parseHex4(unsigned int& outVal) {
        if (pos_ + 4 > s_.size()) return false;
        outVal = 0;
        for (int i = 0; i < 4; ++i) {
            char c = s_[pos_++];
            outVal <<= 4;
            if (c >= '0' && c <= '9') outVal |= static_cast<unsigned int>(c - '0');
            else if (c >= 'a' && c <= 'f') outVal |= static_cast<unsigned int>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') outVal |= static_cast<unsigned int>(c - 'A' + 10);
            else return false;
        }
        return true;
    }

    bool parseString(std::string& out) {
        out.clear();
        if (!consume('"')) return false;
        while (pos_ < s_.size()) {
            char c = s_[pos_++];
            if (c == '"') return true;
            if (c == '\\') {
                if (pos_ >= s_.size()) return false;
                char esc = s_[pos_++];
                switch (esc) {
                    case '"':  out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/':  out.push_back('/'); break;
                    case 'b':  out.push_back('\b'); break;
                    case 'f':  out.push_back('\f'); break;
                    case 'n':  out.push_back('\n'); break;
                    case 'r':  out.push_back('\r'); break;
                    case 't':  out.push_back('\t'); break;
                    case 'u': {
                        unsigned int cp = 0;
                        if (!parseHex4(cp)) return false;
                        if (cp >= 0xD800 && cp <= 0xDBFF && pos_ + 6 <= s_.size() &&
                            s_[pos_] == '\\' && s_[pos_ + 1] == 'u') {
                            pos_ += 2;
                            unsigned int low = 0;
                            if (!parseHex4(low)) return false;
                            cp = 0x10000 + (((cp - 0xD800) << 10) | (low - 0xDC00));
                        }
                        appendUtf8(out, cp);
                        break;
                    }
                    default:
                        out.push_back(esc);
                        break;
                }
            } else {
                out.push_back(c);
            }
        }
        return false;
    }

    bool parseInt(int& outVal) {
        skipWs();
        size_t start = pos_;
        if (pos_ < s_.size() && s_[pos_] == '-') ++pos_;
        if (pos_ >= s_.size() || !std::isdigit(static_cast<unsigned char>(s_[pos_]))) {
            return false;
        }
        while (pos_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[pos_]))) {
            ++pos_;
        }
        if (pos_ < s_.size() && (s_[pos_] == '.' || s_[pos_] == 'e' || s_[pos_] == 'E')) {
            // Skip fractional/exponent part if any
            if (s_[pos_] == '.') {
                ++pos_;
                while (pos_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[pos_]))) ++pos_;
            }
            if (pos_ < s_.size() && (s_[pos_] == 'e' || s_[pos_] == 'E')) {
                ++pos_;
                if (pos_ < s_.size() && (s_[pos_] == '+' || s_[pos_] == '-')) ++pos_;
                while (pos_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[pos_]))) ++pos_;
            }
        }
        outVal = std::atoi(s_.substr(start, pos_ - start).c_str());
        return true;
    }

    bool skipValue() {
        skipWs();
        if (pos_ >= s_.size()) return false;
        char c = s_[pos_];
        if (c == '"') {
            std::string dummy;
            return parseString(dummy);
        }
        if (c == '{') {
            ++pos_;
            skipWs();
            if (consume('}')) return true;
            while (true) {
                std::string k;
                if (!parseString(k)) return false;
                skipWs();
                if (!consume(':')) return false;
                if (!skipValue()) return false;
                skipWs();
                if (consume('}')) return true;
                if (!consume(',')) return false;
                skipWs();
            }
        }
        if (c == '[') {
            ++pos_;
            skipWs();
            if (consume(']')) return true;
            while (true) {
                if (!skipValue()) return false;
                skipWs();
                if (consume(']')) return true;
                if (!consume(',')) return false;
                skipWs();
            }
        }
        if (c == 't' && s_.compare(pos_, 4, "true") == 0) {
            pos_ += 4;
            return true;
        }
        if (c == 'f' && s_.compare(pos_, 5, "false") == 0) {
            pos_ += 5;
            return true;
        }
        if (c == 'n' && s_.compare(pos_, 4, "null") == 0) {
            pos_ += 4;
            return true;
        }
        int dummyNum = 0;
        return parseInt(dummyNum);
    }

    bool parseCommentsArray(std::vector<ShellCheckIssue>& outIssues, std::string& outError) {
        if (!consume('[')) {
            outError = "JSON invalido: esperado '[' em comments.";
            return false;
        }
        skipWs();
        if (consume(']')) return true;

        while (true) {
            ShellCheckIssue issue;
            if (!parseCommentObject(issue, outError)) {
                return false;
            }
            outIssues.push_back(issue);
            skipWs();
            if (consume(']')) return true;
            if (!consume(',')) {
                outError = "JSON invalido: ',' ou ']' esperado em comments.";
                return false;
            }
            skipWs();
        }
    }

    bool parseCommentObject(ShellCheckIssue& issue, std::string& outError) {
        if (!consume('{')) {
            outError = "JSON invalido: esperado '{' no item de comment.";
            return false;
        }
        skipWs();
        if (consume('}')) return true;

        while (true) {
            std::string key;
            if (!parseString(key)) {
                outError = "JSON invalido: chave esperada no item.";
                return false;
            }
            skipWs();
            if (!consume(':')) {
                outError = "JSON invalido: ':' esperado no item.";
                return false;
            }
            skipWs();

            if (key == "line") {
                if (!parseInt(issue.line)) return false;
            } else if (key == "endLine") {
                if (!parseInt(issue.endLine)) return false;
            } else if (key == "column") {
                if (!parseInt(issue.column)) return false;
            } else if (key == "endColumn") {
                if (!parseInt(issue.endColumn)) return false;
            } else if (key == "code") {
                if (!parseInt(issue.code)) return false;
            } else if (key == "level") {
                if (!parseString(issue.level)) return false;
            } else if (key == "message") {
                if (!parseString(issue.message)) return false;
            } else {
                if (!skipValue()) return false;
            }

            skipWs();
            if (consume('}')) return true;
            if (!consume(',')) {
                outError = "JSON invalido: ',' ou '}' esperado no item.";
                return false;
            }
            skipWs();
        }
    }
};

} // namespace

bool parseShellCheckJson1(const std::string& jsonText,
                          std::vector<ShellCheckIssue>& outIssues,
                          std::string& outError) {
    outIssues.clear();
    outError.clear();
    if (jsonText.empty()) {
        return true;
    }
    JsonParser parser(jsonText);
    return parser.parseRoot(outIssues, outError);
}
