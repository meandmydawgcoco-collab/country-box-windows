#include "lang.h"

#include <cstdlib>
#include <cstring>
#include <unordered_map>
#include <vector>

#include <SDL3/SDL.h>

#include "glyphs.h"

namespace {

struct Text { const char *en, *zh; };
const Text kTexts[] = {
#include "lang_zh.inc"
};

bool g_zh = false;

// The texts without a "{}", and those with one: their fixed pieces, in the table's order (the first that fits is taken).
struct Pattern { std::vector<std::string> pieces; const char *zh; };
struct Tables {
    std::unordered_map<std::string, const char *> exact;
    std::vector<Pattern> patterns;
    Tables() {
        for (const Text &t : kTexts) {
            if (!strstr(t.en, "{}")) {
                exact.emplace(t.en, t.zh);
                continue;
            }
            Pattern p{{}, t.zh};
            const char *a = t.en;
            while (const char *b = strstr(a, "{}")) p.pieces.emplace_back(a, b), a = b + 2;
            p.pieces.emplace_back(a);
            patterns.push_back(std::move(p));
        }
    }
};

bool fits(const Pattern &p, const std::string &s, std::vector<std::string> &args) {
    const std::string &first = p.pieces.front(), &last = p.pieces.back();
    if (s.size() < first.size() + last.size() || s.compare(0, first.size(), first) != 0 ||
        s.compare(s.size() - last.size(), last.size(), last) != 0)
        return false;
    args.clear();
    size_t at = first.size(), end = s.size() - last.size();
    for (size_t i = 1; i + 1 < p.pieces.size(); i++) {
        size_t f = s.find(p.pieces[i], at);
        if (f == std::string::npos || f + p.pieces[i].size() > end) return false;
        args.push_back(s.substr(at, f - at));
        at = f + p.pieces[i].size();
    }
    args.push_back(s.substr(at, end - at));
    return true;
}

std::string translate(const std::string &s, int depth) {
    static const Tables t;
    if (auto it = t.exact.find(s); it != t.exact.end()) return it->second;
    if (depth > 2) return s;
    std::vector<std::string> args;
    for (const Pattern &p : t.patterns) {
        if (!fits(p, s, args)) continue;
        std::string out;
        size_t n = 0;
        for (const char *c = p.zh; *c;) {
            if (c[0] == '{' && c[1] == '}') {
                if (n < args.size()) out += translate(args[n], depth + 1);
                n++, c += 2;
            } else out += *c++;
        }
        return out;
    }
    return s;
}

}  // namespace

bool lang_zh_possible() {
    static const bool have = glyphs_have_han();
    return have;
}

void lang_set(const std::string &choice) {
    const char *env = getenv("CB_LAUNCHER_LANG");
    std::string c = env && *env ? env : choice;
    bool zh = c == "zh";
    if (!zh && c != "en") {   // auto: a system set to Simplified Chinese
        int n = 0;
        if (SDL_Locale **l = SDL_GetPreferredLocales(&n)) {
            if (n > 0 && l[0]->language && !strcmp(l[0]->language, "zh")) {
                const char *r = l[0]->country ? l[0]->country : "";
                zh = strcmp(r, "TW") && strcmp(r, "HK") && strcmp(r, "MO");
            }
            SDL_free(l);
        }
    }
    g_zh = zh && lang_zh_possible();
    glyphs_chinese(g_zh);
}

bool lang_zh() { return g_zh; }

std::string tr(const std::string &s) {
    if (!g_zh || s.empty()) return s;
    static std::unordered_map<std::string, std::string> seen;   // the screens ask for the same texts every frame
    if (auto it = seen.find(s); it != seen.end()) return it->second;
    if (seen.size() > 1000) seen.clear();
    return seen[s] = translate(s, 0);
}
