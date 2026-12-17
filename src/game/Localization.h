#pragma once

#include "core/Settings.h"

#include <array>
#include <cstddef>
#include <initializer_list>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace IKore::game {

struct StringTable {
    std::string locale = "en";
    std::map<std::string, std::string> entries;

    void set(const std::string& key, const std::string& value) { entries[key] = value; }
    bool has(const std::string& key) const { return entries.find(key) != entries.end(); }
    std::string get(const std::string& key) const {
        const auto it = entries.find(key);
        return it == entries.end() ? std::string{} : it->second;
    }
};

class Localizer {
public:
    void setDefault(const StringTable& table) {
        fallback_ = table;
        tables_[table.locale] = table;
        if (active_.empty()) active_ = table.locale;
    }

    void addLocale(const StringTable& table) { tables_[table.locale] = table; }
    bool hasLocale(const std::string& locale) const { return tables_.find(locale) != tables_.end(); }
    const std::string& currentLocale() const { return active_; }

    bool setLocale(const std::string& locale) {
        if (!hasLocale(locale)) return false;
        active_ = locale;
        return true;
    }

    std::string get(const std::string& key) const {
        const auto it = tables_.find(active_);
        if (it != tables_.end() && it->second.has(key)) return it->second.get(key);
        if (fallback_.has(key)) return fallback_.get(key);
        return key;
    }

    std::string format(const std::string& key, const std::map<std::string, std::string>& args) const {
        std::string text = get(key);
        for (const auto& [name, val] : args) {
            const std::string token = "{" + name + "}";
            std::size_t cursor = 0;
            std::size_t match = text.find(token, cursor);
            if (match == std::string::npos) continue;
            std::string expanded;
            expanded.reserve(text.size());
            while (match != std::string::npos) {
                expanded.append(text, cursor, match - cursor);
                expanded.append(val);
                cursor = match + token.size();
                match = text.find(token, cursor);
            }
            expanded.append(text, cursor, std::string::npos);
            text = std::move(expanded);
        }
        return text;
    }

    std::vector<std::string> missingKeys(const std::string& locale) const {
        const auto it = tables_.find(locale);
        if (it == tables_.end()) return {};
        return diffKeys(fallback_, it->second);
    }

    std::vector<std::string> orphanKeys(const std::string& locale) const {
        const auto it = tables_.find(locale);
        if (it == tables_.end()) return {};
        return diffKeys(it->second, fallback_);
    }

    bool isComplete(const std::string& locale) const {
        return missingKeys(locale).empty() && orphanKeys(locale).empty();
    }

    void saveLocale(Settings& settings, const std::string& key = "ui.locale") const {
        settings.setString(key, active_);
    }

    void loadLocale(const Settings& settings, const std::string& key = "ui.locale") {
        setLocale(settings.getString(key, active_));
    }

private:
    static std::vector<std::string> diffKeys(const StringTable& source, const StringTable& against) {
        std::vector<std::string> absent;
        for (const auto& [k, _] : source.entries) {
            if (!against.has(k)) absent.push_back(k);
        }
        return absent;
    }

    StringTable fallback_;
    std::map<std::string, StringTable> tables_;
    std::string active_;
};

inline StringTable makeStringTable(const std::string& locale,
                                   std::initializer_list<std::pair<const char*, const char*>> kv) {
    StringTable table;
    table.locale = locale;
    for (const auto& [k, v] : kv) table.set(k, v);
    return table;
}

} // namespace IKore::game

namespace IKore::charta_internal {

inline constexpr std::array<const char*, 9> kLocalizationUiKeys = {
    "hud.coins", "hud.score", "hud.keys", "menu.play", "menu.settings",
    "menu.quit", "prompt.win", "prompt.lose", "prompt.pause",
};

inline game::StringTable localizationTableFromValues(const char* locale,
                                                     const std::array<const char*, 9>& vals) {
    game::StringTable table;
    table.locale = locale;
    for (std::size_t i = 0; i < kLocalizationUiKeys.size(); ++i) table.set(kLocalizationUiKeys[i], vals[i]);
    return table;
}

} // namespace IKore::charta_internal

namespace IKore::game {

inline StringTable defaultUiStrings() {
    return charta_internal::localizationTableFromValues(
        "en", {"Coins: {count}", "Score: {score}", "Keys: {count}", "Play", "Settings", "Quit",
               "You win!", "You lose", "Paused"});
}

inline std::vector<StringTable> shippedUiTranslations() {
    struct LocalePack {
        const char* code;
        std::array<const char*, 9> values;
    };
    static constexpr LocalePack kPacks[] = {
        {"es",
         {"Monedas: {count}", "Puntos: {score}", "Llaves: {count}", "Jugar", "Ajustes", "Salir",
          "¡Has ganado!", "Has perdido", "En pausa"}},
        {"fr",
         {"Pièces : {count}", "Score : {score}", "Clés : {count}", "Jouer", "Paramètres", "Quitter",
          "Vous avez gagné !", "Vous avez perdu", "En pause"}},
        {"de",
         {"Münzen: {count}", "Punkte: {score}", "Schlüssel: {count}", "Spielen", "Einstellungen",
          "Beenden", "Gewonnen!", "Verloren", "Pausiert"}},
        {"pt-BR",
         {"Moedas: {count}", "Pontos: {score}", "Chaves: {count}", "Jogar", "Configurações", "Sair",
          "Você venceu!", "Você perdeu", "Pausado"}},
    };
    std::vector<StringTable> result;
    result.reserve(4);
    for (const auto& pack : kPacks) {
        result.push_back(charta_internal::localizationTableFromValues(pack.code, pack.values));
    }
    return result;
}

inline Localizer makeShippedLocalizer() {
    Localizer loc;
    loc.setDefault(defaultUiStrings());
    for (const auto& table : shippedUiTranslations()) loc.addLocale(table);
    return loc;
}

} // namespace IKore::game
