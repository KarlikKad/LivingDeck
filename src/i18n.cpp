#include "i18n.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <unordered_map>
#include <utility>
#include <vector>

namespace {

int gLanguageOverride = -1;

bool startsWith(const std::string& value, const char* prefix) {
    const std::string p(prefix);
    return value.size() >= p.size() && value.compare(0, p.size(), p) == 0;
}

void replaceAll(std::string& value, const std::string& from, const std::string& to) {
    if (from.empty()) return;
    size_t pos = 0;
    while ((pos = value.find(from, pos)) != std::string::npos) {
        value.replace(pos, from.size(), to);
        pos += to.size();
    }
}

bool localeIsCzech(const char* locale) {
    if (!locale || !*locale) return false;
    std::string name(locale);
    std::transform(name.begin(), name.end(), name.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return startsWith(name, "cs") || startsWith(name, "cz");
}

const std::unordered_map<std::string, std::string>& translations() {
    static const std::unordered_map<std::string, std::string> values = {
        {"Settings", "Nastavení"},
        {"General", "Obecné"},
        {"Choose your language", "Vyberte jazyk"},
        {"Select a language. You can change it later in Settings.", "Vyberte jazyk. Později jej můžete změnit v Nastavení."},
        {"Use Up/Down to choose a language    A to continue",
         "Nahoru/dolů: vyberte jazyk    A: pokračovat"},
        {"English", "English"},
        {"Czech", "Čeština"},
        {"Themes", "Motivy"},
        {"Wallpaper", "Tapeta"},
        {"Tiles", "Dlaždice"},
        {"Keyboard layout: ", "Rozložení klávesnice: "},
        {"Language: ", "Jazyk: "},
        {"Czech", "Čeština"},
        {"Apps", "Aplikace"},
        {"Done", "Hotovo"},
        {"D-pad / arrows select    A choose    B close", "D-pad / šipky: pohyb    A: vybrat    B: zavřít"},
        {"Themes  >", "Motivy  >"},
        {"Wallpaper  >", "Tapeta  >"},
        {"Tiles  >", "Dlaždice  >"},
        {"Apps  >", "Aplikace  >"},
        {"General  >", "Obecné  >"},
        {"A / Left / Right change    B back", "A / vlevo / vpravo: změnit    B: zpět"},
        {"Off", "Vypnuto"},
        {"Fast", "Rychle"},
        {"Normal", "Normálně"},
        {"Slow", "Pomalu"},
        {"Show app icons: ", "Zobrazovat ikony aplikací: "},
        {"Show keybind hints: ", "Zobrazovat nápovědu ovládání: "},
        {"Show button tips: ", "Zobrazovat nápovědu tlačítek: "},
        {"Check for updates", "Zkontrolovat aktualizace"},
        {"Download update: ", "Stáhnout aktualizaci: "},
        {"Checking for updates...", "Kontroluji aktualizace..."},
        {"Downloading update...", "Stahuji aktualizaci..."},
        {"Update downloaded - install", "Aktualizace stažena – nainstalovat"},
        {"Update download failed", "Stažení aktualizace selhalo"},
        {"Installing update", "Instaluji aktualizaci"},
        {"Starting the update installer", "Spouštím instalátor aktualizace"},
        {"Install updates through your package manager", "Aktualizujte pomocí správce balíčků"},
        {"An update download is already running", "Stažení aktualizace již probíhá"},
        {"Could not start the update installer", "Instalační program aktualizace se nepodařilo spustit"},
        {"Could not prepare the update", "Aktualizaci se nepodařilo připravit"},
        {"Could not start the update", "Aktualizaci se nepodařilo spustit"},
        {"Update check failed", "Kontrola aktualizací selhala"},
        {"Could not check for updates", "Aktualizace se nepodařilo zkontrolovat"},
        {"Up to date", "Máte aktuální verzi"},
        {"An update check is already running", "Kontrola aktualizací již probíhá"},
        {"Tile opacity: ", "Neprůhlednost dlaždic: "},
        {"Layout: ", "Rozvržení: "},
        {"2 rows, scroll sideways", "2 řady, posun do stran"},
        {"Grid, scroll down", "Mřížka, posun dolů"},
        {"Animations: ", "Animace: "},
        {"Back", "Zpět"},
        {"On", "Zapnuto"},
        {"A choose / change    Left/Right adjust    B back", "A: vybrat / změnit    vlevo / vpravo: upravit    B: zpět"},
        {"Fill", "Vyplnit"},
        {"Fit", "Přizpůsobit"},
        {"Stretch", "Roztáhnout"},
        {"Image: ", "Obrázek: "},
        {"Slideshow folder: ", "Složka prezentace: "},
        {"Fit: ", "Přizpůsobení: "},
        {"Dimming: ", "Ztmavení: "},
        {"Remove wallpaper", "Odebrat tapetu"},
        {"Add theme is coming soon", "Přidávání motivů bude brzy dostupné"},
        {"Custom themes: JSON files in config/themes", "Vlastní motivy: soubory JSON v config/themes"},
        {"  [Active]", "  [Aktivní]"},
        {"LivingDeck Light", "LivingDeck – světlý"},
        {"Midnight", "Půlnoc"},
        {"Ocean", "Oceán"},
        {"Violet", "Fialová"},
        {"+ Add theme", "+ Přidat motiv"},
        {"D-pad / arrows select    A choose    B back", "D-pad / šipky: pohyb    A: vybrat    B: zpět"},
        {"+ Add app", "+ Přidat aplikaci"},
        {"Add app", "Přidat aplikaci"},
        {"Add from installed apps", "Přidat z nainstalovaných aplikací"},
        {"Edit app", "Upravit aplikaci"},
        {"Delete app", "Odebrat aplikaci"},
        {"A edit selected app    B back", "A: upravit vybranou aplikaci    B: zpět"},
        {"A delete selected app    B back", "A: odebrat vybranou aplikaci    B: zpět"},
        {"No apps yet", "Zatím tu nejsou žádné aplikace"},
        {"A choose    B back", "A: vybrat    B: zpět"},
        {"Name", "Název"},
        {"Type", "Typ"},
        {"Target", "Cíl"},
        {"Arguments", "Argumenty"},
        {"Delete", "Odebrat"},
        {"Save", "Uložit"},
        {"Cancel", "Zrušit"},
        {"Binary", "Program"},
        {"App", "Aplikace"},
        {"A select    Left/Right change option    B cancel", "A: vybrat    vlevo / vpravo: změnit volbu    B: zrušit"},
        {"Tip: use Start-Process -Wait so LivingDeck waits for the app to close",
         "Tip: použijte Start-Process -Wait, aby LivingDeck čekal na zavření aplikace"},
        {"Tip: use start /wait or run the program directly so LivingDeck waits for it",
         "Tip: použijte start /wait nebo spusťte program přímo, aby LivingDeck počkal na jeho ukončení"},
        {"A type    B backspace    X space    Y shift    Start done    Back cancel",
         "A: psát    B: smazat znak    X: mezera    Y: Shift    Start: hotovo    Zpět: zrušit"},
        {"Shift", "Shift"},
        {"Space", "Mezerník"},
        {"Name and target are required", "Vyplňte název a cíl aplikace"},
        {"Target (file path, Flatpak app id or Snap name)", "Cíl (cesta k souboru, ID aplikace Flatpak nebo název Snapu)"},
        {"Arguments (use quotes around values with spaces)", "Argumenty (hodnoty s mezerami uzavřete do uvozovek)"},
        {"Choose an AppImage", "Vyberte AppImage"},
        {"Choose an image", "Vyberte obrázek"},
        {"Choose a folder", "Vyberte složku"},
        {"Choose a program", "Vyberte program"},
        {"Nothing to show here (X: hidden files, Y: all files)", "Není co zobrazit (X: skryté soubory, Y: všechny soubory)"},
        {"A open/choose    B up    Left/Right page    X hidden: on    Y all files: on    Back cancel",
         "A: otevřít / vybrat    B: nahoru    vlevo / vpravo: stránka    X: skryté zapnuto    Y: všechny soubory zapnuto    Zpět: zrušit"},
        {"A open/choose    B up    Left/Right page    X hidden: on    Y all files: off    Back cancel",
         "A: otevřít / vybrat    B: nahoru    vlevo / vpravo: stránka    X: skryté zapnuto    Y: všechny soubory vypnuto    Zpět: zrušit"},
        {"A open/choose    B up    Left/Right page    X hidden: off    Y all files: on    Back cancel",
         "A: otevřít / vybrat    B: nahoru    vlevo / vpravo: stránka    X: skryté vypnuto    Y: všechny soubory zapnuto    Zpět: zrušit"},
        {"A open/choose    B up    Left/Right page    X hidden: off    Y all files: off    Back cancel",
         "A: otevřít / vybrat    B: nahoru    vlevo / vpravo: stránka    X: skryté vypnuto    Y: všechny soubory vypnuto    Zpět: zrušit"},
        {"Nothing found (X to change the search)", "Nic nenalezeno (X: změnit hledání)"},
        {"Choose from the list", "Vyberte ze seznamu"},
        {"Search", "Hledat"},
        {"type to search, or press X", "pište nebo stiskněte X"},
        {"A tick    Start (F3) add ticked    X search    Y filter    Left/Right page    Back cancel",
         "A: označit    Start (F3): přidat označené    X: hledat    Y: filtr    vlevo / vpravo: stránka    Zpět: zrušit"},
        {"A choose    X search    Left/Right page", "A: vybrat    X: hledat    vlevo / vpravo: stránka"},
        {"A choose    X search    Left/Right page    Y browse files    Back cancel",
         "A: vybrat    X: hledat    vlevo / vpravo: stránka    Y: procházet soubory    Zpět: zrušit"},
        {"Y browse files", "Y: procházet soubory"},
        {"A launch    Y edit    Up / Tab focus gear    A / X open settings    Back quit",
         "A: spustit    Y: upravit    nahoru / Tab: nabídka    A / X: nastavení    Zpět: ukončit"},
        {"Saved", "Uloženo"},
        {"Config file has errors - change not saved (see terminal)", "Konfigurační soubor obsahuje chyby – změna nebyla uložena (viz terminál)"},
        {"Settings JSON is invalid; repair settings.json before saving", "Soubor settings.json není platný; před uložením ho opravte"},
        {"Could not save settings.json (see terminal)", "Soubor settings.json se nepodařilo uložit (viz terminál)"},
        {"Could not load slideshow images", "Nepodařilo se načíst obrázky prezentace"},
        {"Could not load animated wallpaper", "Nepodařilo se načíst animovanou tapetu"},
        {"Could not load wallpaper", "Nepodařilo se načíst tapetu"},
        {"Could not load the wallpaper", "Nepodařilo se načíst tapetu"},
        {"All", "Vše"},
        {"Flatpak", "Flatpak"},
        {"Snap", "Snap"},
        {"AppImage", "AppImage"},
        {"Deleted: ", "Odebráno: "},
    };
    return values;
}

}  // namespace

bool isCzech() {
    if (gLanguageOverride >= 0) return gLanguageOverride == 1;
    if (const char* override = std::getenv("LIVINGDECK_LANG")) {
        std::string value(override);
        std::transform(value.begin(), value.end(), value.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (value == "cs" || startsWith(value, "cs_") || startsWith(value, "cs-")) return true;
        if (value == "en" || startsWith(value, "en_") || startsWith(value, "en-")) return false;
    }
    for (const char* name : {"LC_ALL", "LC_MESSAGES", "LANGUAGE", "LANG"}) {
        const char* locale = std::getenv(name);
        if (locale && *locale) return localeIsCzech(locale);
    }
    return false;
}

void setLanguage(const std::string& language) {
    if (language == "cs") gLanguageOverride = 1;
    else if (language == "en") gLanguageOverride = 0;
    else gLanguageOverride = -1;
}

std::string localizeText(const std::string& text) {
    if (!isCzech()) return text;
    const auto& catalog = translations();
    auto exact = catalog.find(text);
    if (exact != catalog.end()) return exact->second;

    for (const auto& pair : {std::pair<const char*, const char*>{"LivingDeck Light", "LivingDeck – světlý"},
                             {"Midnight", "Půlnoc"}, {"Ocean", "Oceán"}, {"Violet", "Fialová"}}) {
        const std::string source(pair.first);
        if (text == source || text == source + "  [Active]") {
            std::string out(pair.second);
            out += text.substr(std::string(pair.first).size());
            replaceAll(out, "  [Active]", "  [Aktivní]");
            return out;
        }
    }

    // Keep user-provided filenames and names intact while translating their labels.
    for (const auto& pair : {std::pair<const char*, const char*>{"Keyboard layout: ", "Rozložení klávesnice: "},
                             {"Show app icons: ", "Zobrazovat ikony aplikací: "},
                              {"Show keybind hints: ", "Zobrazovat nápovědu ovládání: "},
                              {"Show button tips: ", "Zobrazovat nápovědu tlačítek: "},
                              {"Update available: ", "Je dostupná aktualizace: "},
                              {"Download update: ", "Stáhnout aktualizaci: "},
                             {"Tile opacity: ", "Neprůhlednost dlaždic: "},
                             {"Layout: ", "Rozvržení: "},
                             {"Animations: ", "Animace: "},
                             {"Image: ", "Obrázek: "},
                             {"Slideshow folder: ", "Složka prezentace: "},
                             {"Fit: ", "Přizpůsobení: "},
                             {"Dimming: ", "Ztmavení: "},
                             {"Deleted: ", "Odebráno: "}}) {
        if (startsWith(text, pair.first)) {
            std::string out(pair.second);
            std::string value = text.substr(std::string(pair.first).size());
            if (value == "none") value = pair.first[0] == 'I' ? "žádný" : "žádná";
            else if (std::string(pair.first) != "Image: " &&
                     std::string(pair.first) != "Slideshow folder: " &&
                     std::string(pair.first) != "Deleted: ")
                value = localizeText(value);
            return out + value;
        }
    }

    if (startsWith(text, "Added ")) {
        const size_t split = text.find(' ', 6);
        if (split != std::string::npos) {
            const std::string count = text.substr(6, split - 6);
            const std::string noun = text.substr(split + 1);
            if (!count.empty() && std::all_of(count.begin(), count.end(), [](unsigned char c) { return std::isdigit(c); }) &&
                (noun == "app" || noun == "apps"))
                return "Přidáno aplikací: " + count;
        }
    }

    std::string out = text;
    replaceAll(out, "  [Active]", "  [Aktivní]");
    replaceAll(out, " selected    showing: ", " vybráno    filtr: ");
    replaceAll(out, " found", " nalezeno");
    replaceAll(out, "filtr: Apps", "filtr: aplikace");
    replaceAll(out, "filtr: All", "filtr: vše");
    return out;
}
