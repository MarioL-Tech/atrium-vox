#define SDL_MAIN_HANDLED
#include <SDL.h>
#include "../firmware/communication/mock.hpp"
#include "../firmware/display/face.hpp"
#include <cstdio>
#include <ctime>
#ifdef VOX_GREETINGS
#include "greetings.hpp"
#endif

struct Screen {
    vox::Color pixels[240][240]{};
    void span(int x, int y, int width, vox::Color color) {
        std::fill_n(&pixels[y][x], width, color);
    }
};

int main(int argc, char** argv) {
    vox::Daily schedule;
    for (int i=1;i<argc;++i) {
        std::string_view flag = argv[i];
        auto option = flag=="--alarm" ? &schedule.alarm : flag=="--wake" ? &schedule.wake :
                      flag=="--bedtime" ? &schedule.bed : nullptr;
        if (!option || ++i>=argc || (option->minute=vox::minuteOfDay(argv[i]))<0) {
            std::fputs("Usage: vox [--alarm HH:MM] [--wake HH:MM] [--bedtime HH:MM]\n",stderr);
            return 2;
        }
    }
    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO) != 0) return 1;
    vox::Mock mock;
#ifdef VOX_GREETINGS
    Greetings meter;
    if (!meter.init()) {
        std::fputs("Greeting voice unavailable\n",stderr);
        SDL_Quit();
        return 1;
    }
#else
    vox::Meter meter;
#endif
    auto window = SDL_CreateWindow("Vox | Space: talk  B: bedtime  O: off  L: wake  M: mute",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 480,480,0);
    auto renderer = window ? SDL_CreateRenderer(window,-1,SDL_RENDERER_SOFTWARE) : nullptr;
    auto texture = renderer ? SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGB565,
        SDL_TEXTUREACCESS_STREAMING,240,240) : nullptr;
    if (!texture) {
        std::fprintf(stderr,"Cannot start simulator: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    vox::Vox device(mock,meter);
    bool muted = false, linked = true, running = true;
    bool waveform = false;
    bool music = false;
    unsigned light = 0;
    uint32_t lastBeat = 0;
    auto& local = device.local;
    auto& daily = local.daily;
    daily = schedule;
    device.mute(muted);
    device.link(linked);
    Screen screen;
    while (running) {
        auto now = SDL_GetTicks();
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) running = false;
            if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                device.interrupt();
                device.talk(false);
            }
            if (e.type == SDL_KEYUP && e.key.keysym.sym == SDLK_SPACE) device.talk(false);
            if (e.type != SDL_KEYDOWN || e.key.repeat) continue;
            switch (e.key.keysym.sym) {
            case SDLK_F1: mock.choose(device,vox::Mock::Sarcasm); break;
            case SDLK_F2: mock.choose(device,vox::Mock::Compliment); break;
            case SDLK_F3: mock.choose(device,vox::Mock::Mishap); break;
            case SDLK_F4: mock.choose(device,vox::Mock::Embarrassed); break;
            case SDLK_F5: mock.choose(device,vox::Mock::Complex); break;
            case SDLK_f: daily.profile = static_cast<vox::Profile>((int(daily.profile)+1)%4); break;
            case SDLK_k:
                waveform = false;
                daily.view = static_cast<vox::View>((int(daily.view)+1)%4);
                break;
            case SDLK_i: daily.online = !daily.online; break;
            case SDLK_v:
                if (linked) mock.nextRoute = static_cast<vox::Destination>((int(mock.nextRoute)+1)%4);
                break;
            case SDLK_TAB:
                if (linked) mock.nextBot = static_cast<vox::Presence>((int(mock.nextBot)+1)%3);
                break;
            case SDLK_RETURN: daily.ringing = daily.ringing ? 0 : 60000; break;
            case SDLK_RIGHT: local.nextTimer(); break;
            case SDLK_g:
                device.goodMorning();
#ifdef VOX_GREETINGS
                meter.greet(device,true);
#endif
                break;
            case SDLK_j: local.briefing = !local.briefing; break;
            case SDLK_q: local.whisper = !local.whisper; break;
            case SDLK_z: local.quiet(!local.dnd); break;
            case SDLK_n: local.notify(); break;
            case SDLK_a: {
                constexpr unsigned lux[] = {400,15,160};
                light = (light+1)%3;
                local.light(lux[light]);
                break;
            }
            case SDLK_h: local.sky = static_cast<vox::Sky>((int(local.sky)+1)%4); break;
            case SDLK_y: music = !music; break;
            case SDLK_t: local.addTimer(30); break;
            case SDLK_p: local.addTimer(0,true); break;
            case SDLK_c: local.clearTimer(); break;
            case SDLK_r: mock.reactOnly = !mock.reactOnly; break;
            case SDLK_b:
                if (mock.display(device,vox::DisplayIntent::Bedtime)) {
#ifdef VOX_GREETINGS
                    meter.greet(device,false);
#endif
                }
                break;
            case SDLK_o: mock.display(device,vox::DisplayIntent::ScreenOff); break;
            case SDLK_u: mock.display(device,vox::DisplayIntent::ScreenOn); break;
            case SDLK_l: device.wakeScreen(); break;
            case SDLK_w: waveform = !waveform; break;
            case SDLK_1: mock.choose(device,vox::Mock::General); break;
            case SDLK_2: mock.choose(device,vox::Mock::Puzzle); break;
            case SDLK_3: mock.choose(device,vox::Mock::GoodNews); break;
            case SDLK_4: mock.choose(device,vox::Mock::DifficultDay); break;
            case SDLK_5: mock.choose(device,vox::Mock::Discovery); break;
            case SDLK_6: mock.choose(device,vox::Mock::Mystery); break;
            case SDLK_7: mock.choose(device,vox::Mock::Joke); break;
            case SDLK_8: mock.choose(device,vox::Mock::Late); break;
            case SDLK_ESCAPE: running = false; break;
            case SDLK_SPACE: device.talk(true); break;
            case SDLK_m: muted = !muted; device.mute(muted); break;
            case SDLK_d:
                linked = !linked;
                device.link(linked);
                break;
            case SDLK_x: device.interrupt(); break;
            }
        }
        const auto wall = std::time(nullptr);
        if (auto tm = std::localtime(&wall)) {
            device.wallTime(tm->tm_year*366+tm->tm_yday,
                            tm->tm_hour*3600+tm->tm_min*60+tm->tm_sec);
        }
        if (music && now-lastBeat >= 500) {
            local.pulse();
            lastBeat = now;
        }
        mock.step(device,now);
        char title[160];
        constexpr const char* bots[] = {"Actuarius","Inbox","Planner"};
        constexpr const char* profiles[] = {"Playful","Calm","Professional","Mischievous"};
        constexpr const char* routes[] = {"Vox","Mock phone","Mock PC","Mock Visus"};
        std::snprintf(title,sizeof title,"Vox | Next: %s / %s | %s | %s%s%s%s%s%s",
            bots[int(mock.nextBot)],routes[int(mock.nextRoute)],profiles[int(daily.profile)],
            device.quietOutput() ? "Quiet " : "Normal ",
            local.dnd ? "DND " : "", local.briefing ? "Briefing " : "",
            mock.reactOnly ? "Next: reaction " : "", music ? "Beat " : "",
            device.screenOn() ? "" : "Dark (L: wake)");
        if (std::string_view(SDL_GetWindowTitle(window)) != title)
            SDL_SetWindowTitle(window,title);
        if (device.screenOn()) {
            vox::render(screen,device,now,meter.peak,waveform);
            SDL_UpdateTexture(texture,nullptr,screen.pixels,sizeof screen.pixels[0]);
            SDL_RenderCopy(renderer,texture,nullptr,nullptr);
        } else {
            SDL_SetRenderDrawColor(renderer,0,0,0,255);
            SDL_RenderClear(renderer);
        }
        SDL_RenderPresent(renderer);
        SDL_Delay(20);
    }
    device.link(false);
#ifdef VOX_GREETINGS
    meter.close();
#endif
    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
}
