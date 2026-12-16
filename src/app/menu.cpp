// Main menu app: window + input around ModeScreen (src/app/mode_screen.*). Everything shown is read from the user's disc/ISO on demand into RAM.
#include "app/mode_screen.hpp"
#include "app/song_list_screen.hpp"
#include "app/choice_screen.hpp"
#include "app/mic_assign_screen.hpp"
#include "app/results_screen.hpp"
#include "core/settings.hpp"
#include "script/engine.hpp"
#include <SDL3/SDL.h>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>
using namespace kc;
int main(int argc, char** argv) {
  const char* src = nullptr; std::string lang; double autoQuit = 0; int sel = 0, songSel = 0; bool startInSongs = false; std::string demo; int devStep = 0; bool langGiven = false;   // --step 2|3 opens the player-count / difficulty screen (for screenshots)
#ifdef KC_DEV_CAPTURE
  const char* devDir = nullptr; double shotAt = -1; int autoplay = -1;
#endif
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    if (a == "--source" && i + 1 < argc) src = argv[++i];
    else if (a == "--lang" && i + 1 < argc) { lang = argv[++i]; langGiven = true; }
    else if (a == "--seconds" && i + 1 < argc) autoQuit = std::atof(argv[++i]);
    else if (a == "--select" && i + 1 < argc) sel = std::atoi(argv[++i]);
    else if (a == "--songs") startInSongs = true;
    else if (a == "--results-demo" && i + 1 < argc) demo = argv[++i];   // synthetic numbers only: "score1[,score2]"
    else if (a == "--step" && i + 1 < argc) devStep = std::atoi(argv[++i]);
    else if (a == "--song-select" && i + 1 < argc) songSel = std::atoi(argv[++i]);
#ifdef KC_DEV_CAPTURE
    else if (a == "--dev-out" && i + 1 < argc) devDir = argv[++i];
    else if (a == "--autoplay" && i + 1 < argc) autoplay = std::atoi(argv[++i]);   // dev: act as if song N (1 player, medium, no mic) was chosen
    else if (a == "--dev-shot-at" && i + 1 < argc) shotAt = std::atof(argv[++i]);
#endif
  }
  if (!src) { std::fputs("usage: karaoke-menu --source <iso|/dev/srN> [--lang polish|english|...] [--seconds N]\n", stderr); return 2; }
  auto m = SongMedia::openMenu(src, "gameintro");
  if (!m) { std::fprintf(stderr, "media open failed (err %d)\n", (int)m.error()); return 1; }
  Engine en(**m);   // the game's own scripts configure language and layout
  for (const char* sc : {"scripts\\startupscript", "scripts\\screenguides", "scripts\\registertransitions"}) if (!en.run(sc)) { std::fprintf(stderr, "%s\n", en.lastError.c_str()); return 1; }
  if (lang.empty()) { lang = en.language; for (auto& c : lang) c = char(std::tolower((unsigned char)c)); }
  if (!SDL_Init(SDL_INIT_VIDEO)) { std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError()); return 1; }
  std::printf("video driver: %s, language %s\n", SDL_GetCurrentVideoDriver(), lang.c_str());
  SDL_Window* win = SDL_CreateWindow("karaoke", 1024, 819, SDL_WINDOW_RESIZABLE);
  SDL_Renderer* ren = win ? SDL_CreateRenderer(win, nullptr) : nullptr;
  if (!ren) { std::fprintf(stderr, "window/renderer: %s\n", SDL_GetError()); return 1; }
  SDL_SetRenderVSync(ren, 1);
  SDL_SetRenderLogicalPresentation(ren, ModeScreen::kW, ModeScreen::kH, SDL_LOGICAL_PRESENTATION_LETTERBOX);
  std::string err; auto screen = ModeScreen::create(**m, en, ren, lang, &err);
  if (!screen) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
  screen->select(sel);
  auto songs = SongListScreen::create(**m, en, ren, lang, &err);
  if (!songs) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
  songs->select(songSel);
  auto players = ChoiceScreen::create(**m, en, ren, lang, "SING_PLAYER_SETUP", {"SING_ONE_PLAYER", "SING_TWO_PLAYER"}, &err);
  auto diffs = ChoiceScreen::create(**m, en, ren, lang, "SING_DIFFICULTY", {"SING_EASY", "SING_MEDIUM", "SING_HARD"}, &err);
  if (!players || !diffs) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
  Settings saved = loadSettings();   // last choices, asked again with these preselected
  players->select(saved.players - 1); diffs->select(saved.difficulty);
  enum class Step { Modes, Songs, Players, Difficulty, Mics, Results } step = devStep == 4 ? Step::Mics : devStep == 3 ? Step::Difficulty : devStep == 2 ? Step::Players : startInSongs ? Step::Songs : Step::Modes;
  int chosenSong = -1, nPlayers = 1, chosenDiff = 1; bool quit0 = false;
#ifdef KC_DEV_CAPTURE
  if (autoplay >= 0) { chosenSong = autoplay % songs->count(); quit0 = true; }
#endif
  std::unique_ptr<MicAssignScreen> mics;   // opened when the step is reached, closed when left
  std::string micDevice; int micCh[2] = {-1, -1}; bool swapped = false;
  auto openMics = [&] { std::string e; mics = MicAssignScreen::create(**m, en, ren, lang, nPlayers, true, &e); if (!mics) std::fprintf(stderr, "mic screen: %s\n", e.c_str());
    else if (saved.micSwapped && !saved.micDevice.empty() && mics->deviceName() == saved.micDevice) mics->swap(); };   // same adapter as last time: same blue/red order
  if (step == Step::Mics) openMics();
  std::unique_ptr<ResultsScreen> results;
  if (!demo.empty()) {   // preview of the results screen with made-up numbers (no song, no scoring)
    ResultsData rd; rd.song = "Artist - Title (demo numbers)"; size_t comma = demo.find(','); rd.players = comma == std::string::npos ? 1 : 2;
    for (int i = 0; i < rd.players; i++) { auto& P = rd.p[i]; P.score = uint32_t(std::atoi(demo.c_str() + (i ? comma + 1 : 0))); P.maxPoints = 1000; P.golden = P.score / 10 * 3 / 10; P.rap = 0; P.notes = P.score / 10 - P.golden; }
    results = ResultsScreen::create(**m, ren, lang, rd, &err); if (!results) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; } step = Step::Results;
  }
  using Clock = std::chrono::steady_clock; const auto t0 = Clock::now(); auto last = t0; double clockS = 0;
  bool quit = quit0;
  while (!quit) {
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
      if (ev.type == SDL_EVENT_QUIT) quit = true;
      else if (ev.type == SDL_EVENT_KEY_DOWN) {
        const SDL_Keycode k = ev.key.key;
        const bool left = k == SDLK_LEFT || k == SDLK_A, right = k == SDLK_RIGHT || k == SDLK_D, ok = k == SDLK_RETURN || k == SDLK_SPACE;
        if (step == Step::Songs) {
          if (k == SDLK_ESCAPE) step = Step::Modes;
          else if (right) songs->select(songs->selected() + 1);
          else if (left) songs->select(songs->selected() - 1);
          else if (ok) step = Step::Players;
        } else if (step == Step::Players || step == Step::Difficulty) {
          ChoiceScreen& c = step == Step::Players ? *players : *diffs;
          if (k == SDLK_ESCAPE) step = step == Step::Players ? Step::Songs : Step::Players;
          else if (k == SDLK_DOWN || right || k == SDLK_S) c.select(c.selected() + 1);
          else if (k == SDLK_UP || left || k == SDLK_W) c.select(c.selected() - 1);
          else if (ok) { if (step == Step::Players) { nPlayers = players->selected() + 1; step = Step::Difficulty; } else { chosenDiff = diffs->selected(); step = Step::Mics; openMics(); } }
        } else if (step == Step::Mics) {
          if (k == SDLK_ESCAPE) { mics.reset(); step = Step::Difficulty; }
          else if (mics && (left || right || k == SDLK_TAB)) mics->swap();
          else if (ok) {   // players -> channels; with one player, the active channel (if exactly one) wins over the default
            if (mics && !mics->deviceName().empty()) { micDevice = mics->deviceName(); micCh[0] = mics->channelOf(0); micCh[1] = mics->channelOf(1);
              swapped = micCh[0] == 1;
              if (nPlayers == 1) { if (mics->active(micCh[1]) && !mics->active(micCh[0])) micCh[0] = micCh[1]; micCh[1] = -1; } }
            chosenSong = songs->selected(); quit = true;
          }
        } else if (step == Step::Results) { if (k == SDLK_ESCAPE || ok) quit = true;
        } else if (k == SDLK_ESCAPE) quit = true;
        else if (right) screen->select(screen->selected() + 1);
        else if (left) screen->select(screen->selected() - 1);
        else if (ok) { std::printf("chosen: %s\n", screen->modeName(screen->selected())); if (screen->selected() == 0) step = Step::Songs; }
      }
    }
    const auto now = Clock::now(); const double dt = std::chrono::duration<double>(now - last).count(); screen->advance(dt); songs->advance(dt); if (mics) mics->advance(dt); if (results) results->advance(dt); last = now; clockS = std::chrono::duration<double>(now - t0).count();
    switch (step) { case Step::Songs: songs->draw(); break; case Step::Players: players->draw(); break; case Step::Difficulty: diffs->draw(); break; case Step::Mics: if (mics) mics->draw(); else diffs->draw(); break; case Step::Results: results->draw(); break; default: screen->draw(); }
#ifdef KC_DEV_CAPTURE
    if (devDir && shotAt >= 0 && clockS >= shotAt) {
      if (SDL_Surface* sf = SDL_RenderReadPixels(ren, nullptr)) { SDL_SaveBMP(sf, (std::string(devDir) + "/shot.bmp").c_str()); SDL_DestroySurface(sf); }
      shotAt = -1;
    }
#endif
    SDL_RenderPresent(ren);
    if (autoQuit > 0 && clockS >= autoQuit) quit = true;
  }
  screen.reset(); const uint32_t chosenId = chosenSong >= 0 ? songs->songId(chosenSong) : 0; const std::string chosenLabel = chosenSong >= 0 ? songs->songLabel(chosenSong) : ""; songs.reset(); players.reset(); diffs.reset(); mics.reset(); results.reset();
  SDL_DestroyRenderer(ren); SDL_DestroyWindow(win); SDL_Quit();
  if (chosenId) {   // hand over to the player (same directory as this program), playback only: no microphone options here yet
    std::printf("playing %u (%s), %d player(s), difficulty %d\n", chosenId, chosenLabel.c_str(), nPlayers, chosenDiff); std::fflush(stdout);
    std::string self = argv[0]; const size_t sl = self.rfind('/'); const std::string player = (sl == std::string::npos ? std::string(".") : self.substr(0, sl)) + "/karaoke-play", ids = std::to_string(chosenId), np = std::to_string(nPlayers);
    { Settings now; now.players = nPlayers; now.difficulty = chosenDiff; now.micDevice = micDevice; now.micSwapped = swapped; if (micDevice.empty()) { now.micDevice = saved.micDevice; now.micSwapped = saved.micSwapped; }
      if (!saveSettings(now)) std::fprintf(stderr, "could not save %s\n", settingsPath().c_str()); }
    const char* dn[] = {"easy", "medium", "hard"};
    std::vector<std::string> args{player, "--source", src, "--song", ids, "--label", chosenLabel, "--players", np, "--difficulty", dn[chosenDiff]};
    if (!micDevice.empty()) { args.insert(args.end(), {"--mic", micDevice, "--mic-channel", std::to_string(micCh[0])}); if (nPlayers == 2) { args.push_back("--mic-channel2"); args.push_back(std::to_string(micCh[1])); } }
    else std::fputs("no microphone selected: starting without singing input\n", stderr);
    std::vector<char*> av; for (auto& a : args) av.push_back(a.data()); av.push_back(nullptr);
    std::string exe = player;
#ifdef KC_DEV_CAPTURE
    if (const char* o = std::getenv("KC_PLAYER")) { exe = o; av[0] = exe.data(); }   // dev: stand-in program for loop tests
#endif
    const pid_t pid = fork();
    if (pid == 0) { execv(exe.c_str(), av.data()); std::fprintf(stderr, "cannot start %s\n", exe.c_str()); _exit(127); }
    if (pid < 0) { std::fputs("fork failed\n", stderr); return 1; }
    int st = 0; waitpid(pid, &st, 0);
    std::printf("player finished (%s %d)\n", WIFEXITED(st) ? "exit" : "signal", WIFEXITED(st) ? WEXITSTATUS(st) : WTERMSIG(st)); std::fflush(stdout);
    // back to the song list with the same song selected: start a fresh menu process (window, audio and textures are rebuilt cleanly)
    std::vector<std::string> next{argv[0], "--source", src, "--songs", "--song-select", std::to_string(chosenSong)};
    if (langGiven) { next.push_back("--lang"); next.push_back(lang); }
    if (autoQuit > 0) { next.push_back("--seconds"); next.push_back(std::to_string(autoQuit)); }
#ifdef KC_DEV_CAPTURE
    if (devDir) { next.push_back("--dev-out"); next.push_back(devDir); next.push_back("--dev-shot-at"); next.push_back(std::to_string(shotAt < 0 ? 1.0 : shotAt)); }
#endif
    std::vector<char*> nv; for (auto& a : next) nv.push_back(a.data()); nv.push_back(nullptr);
    execv("/proc/self/exe", nv.data());
    std::fputs("cannot restart the menu\n", stderr); return 1;
  }
  return 0;
}
