# Fejlesztési Munkamenet és Architektúra Alapelvek (IDE.md)

Ez a dokumentum rögzíti a repó AI-asszisztált fejlesztésének 5 alappillérét:

1. **Tömör `AGENTS.md` (100–150 sor):** Kizárólag a tech stacket, a valós idejű szálbiztonsági szabályokat, a kódolási konvenciókat és a munkamenet-direktívákat tartalmazza. Semmilyen verziótörténet vagy build changelog nem kerülhet bele.
2. **Dinamikus Állapotkövetés (`STATUS.md`):** Minden munkamenet elején (Check-in) és végén (Check-out) frissítendő rövid státuszfájl az aktuális célokról, elkészült modulokról és nyitott kérdésekről.
3. **Kontextusvédelem (`.aiignore`):** A build mappák, binárisok (`.dll`, `.pdb`, `.obj`), IDE gyorsítótárak és külső OBS SDK könyvtárak szigorú kizárása az AI-indexelésből.
4. **Moduláris Dokumentáció (`docs/` és `milestones/`):**
   - `docs/INDEX.md`: Központi AI Router és forrásfájl-térkép.
   - `docs/ARCHITECTURE.md`: Szálmodell (WinMM MIDI, Audio Callback, OBS GPU Render).
   - `docs/LPD8_MAPPING.md`: Akai LPD8 mk2 hardver- és MIDI-kiosztás.
   - `docs/EFFECTS_CATALOG.md`: A 16 effekt P1–P4 paraméterei.
   - `milestones/BUILD_HISTORY.md`: Minden korábbi és jövőbeli build napló archívuma.
5. **Szálbiztonság-első (Real-time Safety):** Az OBS video render szálon (`video_render`), az audio tap callbackben és a WinMM MIDI callbackben tilos a dinamikus memóriafoglalás (`new`/`malloc`) és a blokkoló mutex használata.
