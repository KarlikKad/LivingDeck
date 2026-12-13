#include "i18n.hpp"

#include <cassert>
#include <cstdlib>

int main() {
    setenv("LIVINGDECK_LANG", "cs", 1);
    assert(isCzech());
    assert(localizeText("Settings") == "Nastavení");
    assert(localizeText("Choose your language") == "Vyberte jazyk");
    assert(localizeText("Czech") == "Čeština");
    assert(localizeText("Select a language. You can change it later in Settings.") ==
           "Vyberte jazyk. Později jej můžete změnit v Nastavení.");
    assert(localizeText("Keyboard layout: QWERTZ") == "Rozložení klávesnice: QWERTZ");
    assert(localizeText("Show app icons: On") == "Zobrazovat ikony aplikací: Zapnuto");
    assert(localizeText("Show keybind hints: Off") == "Zobrazovat nápovědu ovládání: Vypnuto");
    assert(localizeText("Check for updates") == "Zkontrolovat aktualizace");
    assert(localizeText("Update available: 0.4.0") == "Je dostupná aktualizace: 0.4.0");
    assert(localizeText("Layout: 2 rows, scroll sideways") == "Rozvržení: 2 řady, posun do stran");
    assert(localizeText("Animations: Off") == "Animace: Vypnuto");
    assert(localizeText("Image: none") == "Obrázek: žádný");
    assert(localizeText("Added 3 apps") == "Přidáno aplikací: 3");
    assert(localizeText("LivingDeck Light  [Active]") == "LivingDeck – světlý  [Aktivní]");

    setenv("LIVINGDECK_LANG", "en", 1);
    assert(!isCzech());
    assert(localizeText("Settings") == "Settings");
    assert(localizeText("Choose your language") == "Choose your language");
    assert(localizeText("Czech") == "Czech");

    unsetenv("LIVINGDECK_LANG");
    unsetenv("LC_ALL");
    unsetenv("LC_MESSAGES");
    unsetenv("LANGUAGE");
    setenv("LANG", "cs_CZ.UTF-8", 1);
    assert(isCzech());
    setenv("LANG", "en_US.UTF-8", 1);
    assert(!isCzech());
    setLanguage("cs");
    assert(isCzech());
    setLanguage("en");
    assert(!isCzech());
    setLanguage("");
}
