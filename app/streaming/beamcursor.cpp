#include "beamcursor.h"
#include "beammenu.h"
#include "input/input.h"

#ifndef Q_OS_WIN32
#include <netdb.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace BeamCursor {

namespace {

Message* status(char type)
{
    auto* m = new Message();
    m->type = type;
    return m;
}

void post(Message* message)
{
    SDL_Event event = {};
    event.type = SDL_USEREVENT;
    event.user.code = SDL_CODE_BEAM_CURSOR;
    event.user.data1 = message;
    if (SDL_PushEvent(&event) <= 0) {
        delete message;
    }
}

Uint32 u32(const Uint8* p) { return p[0] | p[1] << 8 | p[2] << 16 | (Uint32)p[3] << 24; }
int u16(const Uint8* p) { return p[0] | p[1] << 8; }

// One complete message from the stream; false if the payload is malformed
bool parse(Uint8 type, const std::vector<Uint8>& payload)
{
    const Uint8* p = payload.data();
    if (type == 'P' && payload.size() >= 17) {
        auto* m = new Message();
        m->type = 'P';
        m->crtc = u32(p);
        m->modeWidth = u16(p + 4);
        m->modeHeight = u16(p + 6);
        m->x = (Sint32)u32(p + 8);
        m->y = (Sint32)u32(p + 12);
        m->visible = p[16] != 0;
        post(m);
        return true;
    }
    if (type == 'I' && payload.size() >= 12) {
        int w = u16(p + 4), h = u16(p + 6);
        if (w <= 0 || h <= 0 || w > 512 || h > 512 || payload.size() != 12 + (size_t)w * h * 4) {
            return false;
        }
        auto* m = new Message();
        m->type = 'I';
        m->shape = u32(p);
        m->width = w;
        m->height = h;
        m->offsetX = u16(p + 8);
        m->offsetY = u16(p + 10);
        m->pixels.resize((size_t)w * h);
        SDL_memcpy(m->pixels.data(), p + 12, m->pixels.size() * 4);
        BeamMenu::unpremultiply(m->pixels.data(), (int)m->pixels.size());
        post(m);
        return true;
    }
    // A short P or I is a broken stream; H and unknown types are skipped
    return type != 'P' && type != 'I';
}

}

Client::Client(const std::string& address)
    : m_Thread(nullptr)
{
    size_t colon = address.rfind(':');
    m_Host = address.substr(0, colon);
    m_Port = colon == std::string::npos ? "48100" : address.substr(colon + 1);
    if (m_Host.size() > 2 && m_Host.front() == '[' && m_Host.back() == ']') {
        m_Host = m_Host.substr(1, m_Host.size() - 2);
    }
    SDL_AtomicSet(&m_Quit, 0);
    m_Thread = SDL_CreateThread(threadProc, "BeamCursor", this);
}

Client::~Client()
{
    SDL_AtomicSet(&m_Quit, 1);
    if (m_Thread != nullptr) {
        SDL_WaitThread(m_Thread, nullptr);
    }
}

int Client::threadProc(void* context)
{
    ((Client*)context)->run();
    return 0;
}

void Client::run()
{
#ifndef Q_OS_WIN32
    bool everConnected = false, failReported = false;
    while (!SDL_AtomicGet(&m_Quit)) {
        int fd = -1;
        addrinfo hints = {};
        hints.ai_socktype = SOCK_STREAM;
        addrinfo* result = nullptr;
        if (getaddrinfo(m_Host.c_str(), m_Port.c_str(), &hints, &result) == 0) {
            for (addrinfo* ai = result; ai != nullptr && fd < 0; ai = ai->ai_next) {
                fd = socket(ai->ai_family, ai->ai_socktype | SOCK_CLOEXEC, ai->ai_protocol);
                if (fd >= 0 && connect(fd, ai->ai_addr, ai->ai_addrlen) != 0) {
                    close(fd);
                    fd = -1;
                }
            }
            freeaddrinfo(result);
        }
        if (fd < 0) {
            if (!everConnected && !failReported) {
                failReported = true;
                post(status('F'));
            }
            for (int i = 0; i < 20 && !SDL_AtomicGet(&m_Quit); i++) {
                SDL_Delay(100);
            }
            continue;
        }

        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "Beam: connected to host cursor helper %s:%s",
                    m_Host.c_str(), m_Port.c_str());
        everConnected = true;
        post(status('C'));

        std::vector<Uint8> buffer;
        bool ok = true;
        while (ok && !SDL_AtomicGet(&m_Quit)) {
            pollfd pfd = { fd, POLLIN, 0 };
            int ready = poll(&pfd, 1, 100);
            if (ready == 0) {
                post(nullptr);   // tick: lets debounces and the hotspot solver run
                continue;
            }
            Uint8 chunk[65536];
            ssize_t n = recv(fd, chunk, sizeof(chunk), 0);
            if (n <= 0) {
                break;
            }
            buffer.insert(buffer.end(), chunk, chunk + n);
            size_t used = 0;
            while (buffer.size() - used >= 5) {
                Uint32 length = u32(buffer.data() + used + 1);
                if (length > 2 * 1024 * 1024) {
                    ok = false;
                    break;
                }
                if (buffer.size() - used < 5 + (size_t)length) {
                    break;
                }
                std::vector<Uint8> payload(buffer.begin() + used + 5, buffer.begin() + used + 5 + length);
                ok = parse(buffer[used], payload);
                used += 5 + length;
            }
            buffer.erase(buffer.begin(), buffer.begin() + used);
        }
        close(fd);
        post(status('D'));
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "Beam: host cursor helper disconnected");
    }
#endif
}

}
