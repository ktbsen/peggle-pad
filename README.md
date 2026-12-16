# peggle-pad

Kontrollerstøtte for Peggle Deluxe og Peggle Nights på PC, slik den var på Xbox 360.
Det er en `wsock32.dll` som legges ved siden av `Peggle.exe` (Deluxe) eller `PeggleNights.exe` (Nights).
Spillfilene endres ikke. Samme DLL virker i begge spillene.

## Status

- **Nivå 1, spilling:** virker på Windows (testet i fullskjerm på Peggle Deluxe og Peggle Nights, Steam). Ikke testet på Steam-boksen ennå.
- **Peggle Nights** (16.12.2026): gått gjennom med virtuell kontroller: tittel, hovedmeny, spillerbytte og nytt navn,
  Options, hjelp, Stats og troférommet, Adventure inn i brett, sikt, skudd, X, pause, Level Complete, Quick Play,
  Duel og Quit (se tabellen i `CLAUDE.md`). Rask lasting, egen visning og bildetakt virker som i Deluxe.
- **Nivå 2, menynavigasjon** fra knapp til knapp: gått gjennom skjerm for skjerm med virtuell kontroller
  (se tabellen i `CLAUDE.md`): Adventure, Quick Play, Duel, spillerdialogene, navn, Options, hjelp, Quit.
- **Kontroller-UI i selve bildet:** en myk, glødende ramme som glir til knappen du velger, og knappehint med
  Xbox-symboler og norske ord nederst til venstre i sidefeltet på brede skjermer. Uten sidefelt (4:3-skjerm eller
  lite vindu) legges en liten rad inne i bildet, på den kanten der den dekker færrest knapper, og den blekner etter 4 s.
- **Ingen FPS-teller i bildet** (det var Steams, se under).
  I et brett blekner hintene etter 4 sekunder uten input. Uten egen visning (`Presenter=0`) brukes det gamle overlegget.
- **Pekeren skjules** mens kontrolleren er i bruk, og kommer tilbake når musa beveges.
- **Rask lasting:** lasteskjermen tar under ett sekund i stedet for ca. 12.
- **Egen visning (Windows):** rammeløs fullskjerm i skjermens oppløsning, bikubisk oppskalering, og uskarpe,
  nedtonede sider i stedet for svarte striper. Bildet følger skjermens oppfriskning (målt ca. 140 bilder/s på 144 Hz),
  mens spillets egen klokke fortsatt går 100 tikk i sekundet. Det gjelder nå i hver økt (før avhang det av en
  registerverdi spillet lagret fra forrige gang).

## Kontroller

DLL-en ser selv om du er i en meny eller i et brett.

### I menyer

| Knapp | Gjør |
|---|---|
| Styrekors eller venstre stikk | Hopper fra knapp til knapp. På en glidebryter endrer venstre/høyre verdien. I en liste (spillerlisten) flytter opp/ned valgt linje. |
| A | Velg |
| B | Tilbake (trykker skjermens egen Back/Cancel/No/Done-knapp, Main Menu, eller den runde knappen i hjørnet) |
| LB / RB | Blar (pilene under brettbildene, Previous/Next i hjelpen). Vises som hint bare der det finnes sider. |
| Start | I figurvalget og andre dialoger over brettet: åpner spillets meny (der finnes Main Menu). Ellers som B. |
| Høyre stikk | Fri peker, for det som ikke er knapper |

Hver skjerm starter på knappen som går videre (Play Now!, Continue, Next Level, Retry Level, OK ...), aldri på
Quit, Yes, Leave, Delete eller Main Menu. Et «Er du sikker?»-spørsmål starter på No/Cancel. Når en dialog lukkes,
går markeringen tilbake til knappen som åpnet den.

**Navn** (ny spiller, navn i Duel): opp/ned bytter siste bokstav (A–Z), høyre legger til en bokstav, venstre
sletter. A er ferdig (et tomt navn blir «SPILLER»), B avbryter. Hintene viser dette mens navnefeltet er åpent.

### I et brett

Oppsettet følger konsollversjonen (hentet fra spillhjelpen til Peggle 2 på Xbox, som bruker samme oppsett).

| Knapp | Gjør |
|---|---|
| Venstre stikk, venstre/høyre | Dreier kanonen |
| LT eller RT (hold inne) | Sakte, presis dreiing med venstre stikk |
| LB / RB, styrekors venstre/høyre | Dreier i bittesmå steg (hold inne for å gli sakte) |
| A | Skyt / klikk |
| X (hold inne) | Raskere tid (målt: spillet regner 7–8 ganger raskere, som høyre museknapp) |
| Start | Åpner menyen (trykker Menu-knappen) |
| Høyre stikk | Fri peker |

## Installere

1. Bruk den ferdige `dist/wsock32.dll`, eller bygg selv (se under).
2. Kopier `wsock32.dll` til spillmappen, ved siden av `Peggle.exe` (Deluxe) eller `PeggleNights.exe` (Nights).
3. **Windows:** Start spillet som vanlig fra Steam.
4. **Steam-boksen (Proton):** Sett startvalget i Steam til
   `WINEDLLOVERRIDES="wsock32=n,b" %command%`
5. Første gang spillet starter, lages `peggle-pad.ini` i spillmappen. `peggle-pad.log` skrives på nytt ved hver start
   og viser om kontrolleren og spillvinduet ble funnet.

Fjern `wsock32.dll` for å gå tilbake til originalen. Med `Presenter=1` settes spillet i vindusmodus
(`ScreenMode=0` i `HKCU\Software\Steam\Peggle`), og vinduet gjøres rammeløst av DLL-en. Kryss av for Fullscreen i
spillets Options hvis du går tilbake til originalen og vil ha spillets egen fullskjerm.

Innstillinger i `peggle-pad.ini`: `Presenter` (egen visning av/på), `Borderless` (0 = vanlig vindu, med
`WindowWidth`/`WindowHeight`), `VSync`, `LoadSpeed`, `Overlay` (0 = ingen ramme eller hint), `HideCursor`
(0 = pekeren vises alltid), `SteamOverlay` (se under) og siktehastighetene.

**FPS-telleren nede til venstre** kom ikke fra spillet, men fra Steam: Steams egen FPS-teller i spillet
(Steam → Innstillinger → I spillet → «FPS-teller i spillet»), tegnet av `gameoverlayrenderer.dll` rett inn i
spillets 800x600-bilde. DLL-en setter derfor miljøvariabelen `SteamNoOverlayUIDrawing=1` før skallet starter
spillet, slik at Steam-overlegget ikke tegner noe i bildet (heller ikke varsler eller Shift+Tab-overlegget).
`SteamOverlay=1` i ini-filen lar Steam-overlegget være på (med FPS-teller, hvis den er slått på i Steam).

## Bygge

- Windows: `.\build.ps1` (bruker zig som C-kompilator via en lokal `.venv`), eller `.\build.ps1 -Install` for å
  kopiere rett til spillmappen. Spillet må være lukket.
- Mac/Linux: `make` (krever `mingw-w64`).

Begge gir `build/wsock32.dll`. DLL-en må være 32-bit.

## Slik virker det

`Peggle.exe` (og `PeggleNights.exe`) er bare et DRM-skall fra PopCap. Det pakker ut det egentlige spillet til
`C:\ProgramData\PopCap Games\Peggle\popcapgame1.exe` (Nights: `...\PeggleNights\popcapgame1.exe`) og kjører det derfra. En DLL i spillmappen lastes derfor
bare av skallet, ikke av spillet. Skallet importerer `wsock32.dll` (etter ordinalnummer), og den tar Windows fra
spillmappen. Vår `wsock32.dll` sender alle nettverkskall videre til `ws2_32.dll`, og laster så seg selv inn i
spillprosessen (`CreateRemoteThread` + `LoadLibrary`). Der inne gjør den dette (`src/pad.c`, `src/present.c`):

- leser kontrolleren via XInput (alle fire spor, den som sist ble brukt gjelder),
- leser spillets egen liste over knapper fra minnet, og flytter pekeren til midten av knappen som er valgt,
- i et brett: regner ut et punkt på en sirkel rundt kanonen og sender musemeldinger dit. Peggle sikter mot pekeren,
- kjører spillklokka 20 ganger raskere mens lasteskjermen står (lastingen er bundet til klokka, ikke til arbeid),
- tar over spillets siste «vis bildet»-kall (Blt til primærflaten), kopierer det ferdige 800x600-bildet og tegner
  det selv med Direct3D 11 i spillvinduet,
- tegner ramme og knappehint inn i sitt eget bilde (en pikselshader for rammen, en tekstur for hintene som bare
  lages på nytt når innholdet endres; under 0,1 ms per bilde). Uten egen visning brukes et gjennomsiktig vindu.
- skjuler pekeren (`ShowCursor` på spillets tråd) mens kontrolleren er i bruk. Den kan ikke flyttes bort, for
  spillet godtar bare klikk når den ekte pekeren er over vinduet. Rå museinput viser når den ekte musa brukes.

Ingen filer på disk endres. I minnet skrives tre ting: spillklokkas multiplikator under lasting, hvor bildet
ligger i vinduet (for musetreff), og spillets to flagg for bildeventing (`mWaitForVSync` = 1, `mSoftVSyncWait` = 0).
Spillet lagrer selv `WaitForVSync=1` i registeret når det avsluttes. I tillegg endres 24 byte (Nights: 26) i spillets
kode i minnet, slik at sjekken «er pekeren i vinduet?» bruker hele vinduet og ikke bare 800x600 øverst til venstre
(uten det kunne man ikke skyte i det store vinduet).
DLL-en kjenner igjen spillet på PE-hodet til den utpakkede exe-en (tidsstempel og størrelse) og tar adressene fra en
tabell per spill. Alt sjekkes før det skrives (kodebytene, at flaggene er 0/1, at multiplikatoren står på 1,0); i en
ukjent versjon letes det etter koden med et bytemønster, og det som ikke finnes sikkert, hoppes over med en linje i loggen.
`src/wsock32.def` lages av `tools/gen_def.py` fra den ekte `wsock32.dll`, slik at navn og ordinalnumre stemmer.

Notater fra analysen av Peggle Nights (Steam): samme motor og samme DRM-skall. Den indre exe-en (tidsstempel
`48dc3b3e`) har samme SexyAppBase-oppsett som Deluxe 1.01, men er kompilert uten rammepeker, så koden for
pekersjekken ser annerledes ut (`0x54b131`). Se tabellen i `CLAUDE.md`.

Notater fra analysen av Peggle Deluxe (Steam):
- Den egentlige spill-exe-en ligger som en PE-fil i overlay-dataene til `Peggle.exe` (offset `0x1c5000 + 0x1a2`).
  Det er ingen SteamStub, men spillet må startes fra Steam.
- I fullskjerm er vinduet like stort som skjermen, og bildet ligger sentrert i 4:3. `Stretch=1` i ini-filen er for
  oppsett der bildet strekkes ut.
- Kanonkoden ligger i `Gun.cpp`, rundt `0x477c00–0x484300` i den indre exe-en. Vinkelen regnes
  ut med `_CIatan2` (`0x59e56a`).
