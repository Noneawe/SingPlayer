# Full run test (owner at the machine)

Goal: one pass through everything that was only checked with synthetic singers or stand-ins: mode screen -> song list -> player count -> difficulty -> microphones -> a full song with real singing -> results -> back to the song list. Nothing here writes media anywhere; only `~/.config/karaoke/settings.ini` and `calibration.ini` change.
Run it in a Wayland session with the PS2 disc in the drive and both SingStar microphones plugged into the adapter. Tick each box and note anything odd (what you pressed, what you saw); do not send disc content anywhere.

## Before
- [ ] `tools/regress.sh --source /dev/sr0` prints three "0 problems"/"100% tests passed" blocks (about 80 s). Optional: run it again after the test to compare.
- [ ] `./build/karaoke-calibrate --source /dev/sr0` was done once for this adapter (otherwise the player uses default gates).

## 1. Start
`env -u DISPLAY SDL_VIDEODRIVER=wayland ./build/karaoke-menu --source /dev/sr0`
- [ ] Window opens; "wybierz tryb" screen with the orange bar and six icons appears within a few seconds.
- [ ] Left/Right (or A/D) move the selection; name and description change; the heart follows.

## 2. Songs
- [ ] Enter on the first mode ("sing") opens "wybor piosenki" with covers; Left/Right scroll smoothly through all 30 songs and wrap round.
- [ ] Esc goes back to the mode screen; Enter on "sing" and a song again works.
- [ ] Pick a **duet** song for part B (Norbi & Krawczyk - "Piekny Dzien") and a normal song for part A.

## 3. Players, difficulty, microphones
- [ ] "wybierz liczbe graczy": Down/Up (or W/S) change; the saved choice is preselected; Esc goes back one step.
- [ ] Difficulty screen: same, default medium.
- [ ] Microphone screen: speak into the blue mic only -> only player 1's bar moves; red only -> only player 2's bar. Tab swaps; after a swap the next run starts swapped.
- [ ] Unplug the adapter and re-enter this screen: the "connect the adapter" message appears and Enter still starts the song without singing input.

## 4. Part A: one player, normal song
- [ ] Video and sound start together; lyrics follow the audio; note lane shows outlines.
- [ ] Sing (any pitch is fine, a held tone on a note's pitch is enough): the sung part of a note fills with colour, a ring glows at the "now" line, orange bars beside the score bar move while you make sound.
- [ ] Golden notes (yellow outline with a star) burst a star animation when hit.
- [ ] Space pauses and resumes without audio glitch or lasting A/V offset. (Esc/Q quits the player without results.)
- [ ] Let the song run to the end: results screen appears (counters count up, rank icon, rating text, stars for high ranks); Enter closes it.
- [ ] The menu reappears on the song list with the same song selected.

## 5. Part B: two players, duet
- [ ] Choose two players, medium, the duet song, blue = player 1, red = player 2.
- [ ] Sing into **only** the blue mic during Solo 1 lines, only the red mic during Solo 2 lines: only that player's bar fills; the other player's score stays flat. Then sing into the wrong mic: nothing scores.
- [ ] Results screen shows two columns; Enter returns to the list.

## 6. Settings
- [ ] After part B, `cat ~/.config/karaoke/settings.ini` shows `players=2`, your difficulty, the adapter's name and the right `mic_swapped`.
- [ ] Starting the menu again preselects those values.

## Report back
Anything that failed, looked wrong, or sounded wrong (audio cannot be judged by the assistant), plus: song length played, whether A/V sync looked right, whether scoring felt plausible, any messages printed in the terminal.
