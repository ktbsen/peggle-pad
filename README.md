# peggle-pad

Spill Peggle Deluxe og Peggle Nights fra Steam med en Xbox-kontroller, slik som på Xbox 360. Du trenger ikke mus.

peggle-pad er én liten fil (`wsock32.dll`) som legges i spillmappen. Spillets egne filer endres ikke.
Fjerner du fila, er spillet som før.

## Dette får du

- **Hele spillet med kontroller.** Du kan sikte og skyte, og X spoler fortere. Du kan bla gjennom alle menyene:
  knappen du står på får en myk, lysende ramme, og A trykker den.
- **Knappehint på norsk** med Xbox-symboler (A Velg, B Tilbake, LT Finsikt ...). På en bred skjerm ligger de i
  sidefeltet. Uten plass ved siden av bildet ligger de i kanten av bildet og blekner etter noen sekunder.
- **Skarp fullskjerm i skjermens oppløsning.** Bildet skaleres pent opp, og sidene fylles med et uskarpt, mørkere
  bilde i stedet for svarte striper.
- **Jevn bildeflyt** i takt med skjermen, for eksempel 140 bilder/s på en 144 Hz-skjerm. Spillet går fortsatt i riktig fart.
- **Rask lasting:** lasteskjermen tar under ett sekund i stedet for 12.
- **Pekeren skjules** mens kontrolleren er i bruk, og kommer tilbake når du rører musa. Musa virker som før.
- **Ingen trygge valg ved et uhell.** Hver skjerm starter på knappen som går videre (Play Now!, Continue, Next Level).
  Den starter aldri på Quit, Delete eller Main Menu. «Er du sikker?»-spørsmål starter på No eller Cancel.

## Installere

1. Last ned eller klon prosjektet.
2. Lukk spillet.
3. Dobbeltklikk **`install.cmd`**.

Installasjonen finner Steam-bibliotekene dine og legger `wsock32.dll` ved siden av `Peggle.exe` og
`PeggleNights.exe`. Den legger den i de spillene du har.

- **Ligger det en annen `wsock32.dll` der allerede** (for eksempel en annen modd)? Da spør installasjonen før den
  gjør noe. Svarer du ja, legges den gamle til side som `wsock32.dll.peggle-pad-backup`.
- **Fra kommandolinja:** `powershell -ExecutionPolicy Bypass -File install.ps1`. Med `-Force` spør den ikke.
  Med `-NoPause` venter den ikke på Enter til slutt.

Start spillet fra Steam som vanlig, med kontrolleren koblet til. Første gang lages `peggle-pad.ini` (innstillinger)
og `peggle-pad.log` i spillmappen.

Installere for hånd: kopier `dist\wsock32.dll` til spillmappen.

### Fjerne

Kjør **`install.cmd -Uninstall`**. Det fjerner `wsock32.dll`, `peggle-pad.ini` og `peggle-pad.log`. Det legger også
tilbake en `wsock32.dll` som ble lagt til side.

Til slutt setter det spillets to registerverdier tilbake slik de var før peggle-pad, i
`HKCU\Software\Steam\Peggle` og `...\PeggleNights`:

- `ScreenMode` (vindu/fullskjerm)
- `WaitForVSync`

peggle-pad husker de opprinnelige verdiene i `HKCU\Software\peggle-pad`. Den nøkkelen slettes også.

## Kontroller

### I menyer

| Knapp | Gjør |
|---|---|
| Styrekors eller venstre stikk | Flytter til neste knapp. På en glidebryter endrer venstre/høyre verdien. I en liste flytter opp/ned valgt linje. |
| A | Velg |
| B (eller View/Back) | Tilbake: trykker skjermens Back/Cancel/No/Done/OK, Main Menu eller den runde knappen i hjørnet |
| LB / RB | Blar: pilene i brettvalget, Previous/Next i hjelpen |
| Start | I dialoger over et brett (figurvalg o.l.): åpner brettets meny. Ellers som B. |
| Høyre stikk | Fri peker, for det som ikke er knapper |

**Navn** (ny spiller, navn i Duel):

- opp/ned bytter bokstav
- høyre legger til en bokstav
- venstre sletter
- A er ferdig, B avbryter

### I et brett

| Knapp | Gjør |
|---|---|
| Venstre stikk | Sikter (dreier kanonen) |
| LT eller RT (hold) | Finsikt: sakte, presis dreiing |
| LB / RB, styrekors venstre/høyre | Bittesmå steg (hold for å gli sakte) |
| A | Skyt |
| X (hold) | Raskere tid |
| Start (eller View/Back) | Pause (spillets meny). B går tilbake til spillet. |
| Høyre stikk | Fri peker |

## Innstillinger

`peggle-pad.ini` i spillmappen lages første gang spillet starter, med forklaring på norsk.

- **Ta i bruk en endring:** start spillet på nytt.
- **Tilbake til standard:** slett fila.

| Innstilling | Standard | Hva |
|---|---|---|
| `Presenter` | 1 | Egen visning: skarp fullskjerm, uskarpe sider, jevn bildeflyt. 0 = spillets eget lille vindu. |
| `Borderless` | 1 | Rammeløs fullskjerm. 0 = vanlig vindu, størrelse fra `WindowWidth`/`WindowHeight`. |
| `VSync` | 1 | Bildene følger skjermens oppfriskning |
| `Overlay` | 1 | Ramme og knappehint. 0 = av. |
| `HideCursor` | 1 | Skjul pekeren mens kontrolleren brukes |
| `LoadSpeed` | 20 | Hvor mye fortere lasteskjermen går. 1 = som originalen. |
| `SteamOverlay` | 0 | 1 = la Steam-overlegget tegne i spillet (se Feilsøking) |
| `AimDegPerSec`, `SlowFactor`, `StepDeg`, `Deadzone`, `MenuCursorSpeed` | | Siktefart, finsikt, steg, dødsone og pekerfart |

## Steam-boksen (SteamOS / Bazzite / Proton)

> **Testet med Peggle Nights på Bazzite (16.12.2026).** DLL-en lastes, kontrolleren virker, og lasteskjermen tar
> 1,2 sekunder. Peggle Deluxe er ikke prøvd ennå, men gjøres på samme måte med app-ID 3480.

1. Installer spillet i Steam og start det én gang, slik at Proton lager spillets prefiks. Avslutt spillet.
2. Kopier `dist/wsock32.dll` til spillmappen:
   `~/.local/share/Steam/steamapps/common/Peggle Nights/` eller `.../Peggle Deluxe/`.
3. Be Proton bruke vår `wsock32`. Uten dette bruker Proton sin egen og overser fila. Velg én av disse:
   - **I spillets Wine-register** (virker uten startvalg, overlever omstart av Steam). Mens spillet *ikke* kjører,
     legg til `"wsock32"="native,builtin"` under `[Software\\Wine\\DllOverrides]` i
     `~/.local/share/Steam/steamapps/compatdata/<app-ID>/pfx/user.reg` (Nights = 3540, Deluxe = 3480).
   - **Eller i Steam:** Egenskaper → Startvalg: `WINEDLLOVERRIDES="wsock32=n,b" %command%`
4. Start spillet. Det virker hvis `peggle-pad.log` dukker opp i spillmappen og viser `pad: controller connected`.

**På Steam-boksen slår peggle-pad selv av den egne visningen og hintvinduet** (loggen sier
`running under Wine/Proton`). Gamescope skalerer spillets eget bilde. Du får kontroll, rask lasting og trygge
startknapper, men ikke de uskarpe sidene, knappehintene eller den lysende rammen. Grunnen:

- Den egne visningen fikk gamescope til å krasje på grafikkortet, og hele TV-økten startet på nytt.
- Hintvinduet viste seg som en ugjennomsiktig blå flate over hele spillet.

## Feilsøking

Se først i `peggle-pad.log` i spillmappen. Den skrives på nytt ved hver start.

- **Spillet starter ikke i det hele tatt.** Start det fra Steam, ikke ved å dobbeltklikke exe-fila. Hjelper ikke det,
  kjør `install.cmd -Uninstall` og se om originalen starter.
- **Kontrolleren gjør ingenting.** Se etter `pad: controller connected` i loggen. Kontrolleren må være en
  XInput-kontroller (Xbox-kontroller eller en som oppfører seg som en). Med PlayStation-kontroller: slå på
  Steam Input for spillet.
- **Lite vindu i stedet for fullskjerm.** Se etter `present:` i loggen.
  - Uten Direct3D 11 (`d3d11.dll` eller `d3dcompiler_47.dll` mangler) slår peggle-pad av den egne visningen og lar
    spillet vise seg selv. Kontrollen virker fortsatt.
  - Spillets egen fullskjerm kan slås på i spillets Options.
- **Steam-overlegget (Shift+Tab, varsler, FPS-teller) vises ikke.** Det er med vilje. Steams overlegg tegner rett inn
  i spillets lille 800x600-bilde, ikke i den skarpe fullskjermen. Det ble uskarpt, kunne dekke knapper og ville bli
  speilet ut i de uskarpe sidene. `SteamOverlay=1` slår det på igjen.
- **Spillet ble minimert og går litt tregere etterpå** (ca. 98 i stedet for 140 bilder/s). Det er kjent og ufarlig,
  og spillet går i riktig fart. Start spillet på nytt for full bildeflyt.
- **Noe annet ser rart ut.** Sett `Presenter=0` i ini-fila. Da får du spillets eget vindu, med kontroll som før.

## Slik virker det

`Peggle.exe` og `PeggleNights.exe` er bare et kopibeskyttelsesskall fra PopCap.

1. Skallet pakker ut det egentlige spillet til `C:\ProgramData\PopCap Games\...\popcapgame1.exe` og starter det derfra.
2. Skallet laster `wsock32.dll` fra spillmappen. Det er vår fil: den sender alle nettverkskall videre til Windows.
3. Vår fil laster seg selv inn i spillprosessen (`CreateRemoteThread` + `LoadLibrary`).

Inne i spillet gjør den dette:

- **Leser kontrolleren** med XInput.
- **Leser spillets egen liste over knapper** fra minnet (SexyApp-motorens widgettre, med klassenavn fra RTTI) og
  flytter pekeren dit. I et brett regner den ut et punkt på en sirkel rundt kanonen, og spillet sikter mot pekeren.
- **Tar over spillets siste «vis bildet»-kall** (DirectDraw Blt), kopierer det ferdige 800x600-bildet og tegner det
  selv med Direct3D 11:
  - oppskalert
  - med uskarpe sider
  - med ramme og knappehint
  - Står spillet stille (for eksempel i pausemenyen tegner det bare to bilder i sekundet), viser en egen tråd det
    siste bildet på nytt, så rammen og hintene fortsatt beveger seg jevnt.
- **Kjører spillklokka 20 ganger raskere** mens lasteskjermen står. Lastingen venter på klokka, ikke på arbeid.

Ingen filer på disk endres. I minnet endrer den:

- noen få av spillets egne verdier: spillklokkas fart under lasting, hvor bildet ligger i vinduet, og spillets to
  flagg for bildeventing
- 24 byte av spillets kode (26 i Nights), slik at sjekken «er pekeren i vinduet?» gjelder hele vinduet

Alt sjekkes før det skrives, og det som ikke stemmer, hoppes over med en linje i loggen. DLL-en kjenner igjen hvert
spill på exe-ens PE-hode. I en ukjent versjon leter den etter koden med et bytemønster, eller lar det være.

Utviklernotater, adresser og testresultater står i `CLAUDE.md`.

## Bygge

- **Windows:** `.\build.ps1`. Den bruker zig som C-kompilator fra en lokal `.venv`. Resultatet er `build\wsock32.dll`.
  `.\build.ps1 -Install` kopierer den til spillmappen (spillet må være lukket).
- **Mac/Linux:** `make` (krever `mingw-w64`).

DLL-en må være 32-bit. Versjonsnummeret står i `src/version.h` og vises i fila sine egenskaper og øverst i loggen.
`src/wsock32.def` lages av `tools/gen_def.py`, slik at navn og ordinalnumre stemmer med Windows sin `wsock32.dll`.
Når en versjon virker, kopieres den til `dist\wsock32.dll`.
