<!-- SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available -->
# Enoa Studio na hostitelském počítači

Pro přesný náhled webu otevři místní složku projektu na počítači s Pythonem 3.9+ a PHP CLI v PATH.

    python3 tools/studio-web/studio.py /cesta/k/projektu

Vlevo vyber soubor, uprostřed uprav kód a vpravo uvidíš výsledek ve skutečném prohlížeči. Ctrl+S uloží soubor a znovu načte stránku. Volba **Automaticky ukládat** zapisuje změny na disk po krátké pauze v psaní. Otevření CSS nebo JS ponechá poslední stránku v náhledu. Odkaz **Otevřít zvlášť** zobrazí stránku v samostatné kartě. Server ukonči Ctrl+C.

PHP běží pod účtem uživatele hostitele. Otevírej vlastní nebo důvěryhodné projekty. Používají se dva místní porty, jeden pro editor a druhý pro aplikaci. Spouštěcí odkaz s přístupem k editoru patří jen tobě. Změnu souboru jiným editorem Studio při ukládání zjistí.

Tento režim pracuje přímo se soubory na hostiteli. Projekt uložený pouze na virtuálním disku EnoaOS nejprve exportuj. Nativní Studio má zatím textový náhled a vestavěný server EnoaOS u PHP vrací chybovou stránku s informací o chybějícím runtime. Pro projekty vyžadující databázi, rozšíření PHP nebo specifická pravidla webserveru je třeba zajistit jejich vlastní konfiguraci.
