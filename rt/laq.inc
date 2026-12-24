// LAQ - Lossless Audio Quality (mod "laq", included by audio.cpp). The games' music is mono 44.1 kHz MP3 inside the
// SWF; the player's own copy of the soundtrack (Danny Baranowsky's, FLAC / WAV / Ogg / MP3, in mods/LAQ/) is played
// instead, in stereo and at its own quality.
//
// The games split each song into an intro ("m3-0.mp3") and a loop ("m3-1.mp3"), and the soundtrack's files are whole
// songs (intro, the loop twice, an ending), named as the album names them. So nothing goes by names: each piece of
// the game's music is FOUND in the files by its sound - once, in the background, the first time (or when the files
// change), the result kept in saves/laq_<game>.txt:
//   1. an onset envelope (10 ms frames: the rise of the log energy of the signal's first difference) of every game
//      piece and of every file; each piece's envelope is cross-correlated with each file's (FFT): the best places;
//   2. at those places, 0.75 s of the piece is compared sample by sample with the file (+/- 14 ms): the exact frame
//      where the piece starts in the file, and how alike they are (normalized correlation: the same recording is well
//      above 0.9 even against the game's MP3; under 0.7 it is not taken);
//   3. the piece's loudness against the file's there: the file is played that much louder or softer (the games' mix
//      of music and effects stays as it was).
// A loop found twice in its song (it plays twice there) is taken at its first place.
// Playing: when the game starts a piece that was found, its stretch of the file (exactly as long as the piece, so the
// game's own looping and timing don't change) is decoded by a worker thread into memory (a few seconds' work for a
// whole song, never on the game's threads) and played from there; until it is ready the game's MP3 plays, and when it
// is, the channel goes over to it where it is (the same frame). Decoded pieces are kept up to a budget (least
// recently played out first); the other pieces of the same song are decoded too, ahead (the loop after its intro).
#ifndef __PSP__
// (its headers: at the top of audio.cpp, outside the namespace)

namespace laq {

// ---- a soundtrack file: FLAC, WAV, Ogg Vorbis or MP3 (rate, channels, frames; seek; interleaved floats)
static size_t cbRead(void* u, void* b, size_t n) { return fread(b, 1, n, (FILE*)u); }
static bool cbSeek(void* u, int off, int origin) { return fseek((FILE*)u, off, origin == 0 ? SEEK_SET : origin == 1 ? SEEK_CUR : SEEK_END) == 0; }
static bool cbTell(void* u, int64_t* p) { long t = ftell((FILE*)u); if (t < 0) return false; *p = t; return true; }
struct Src {
    int kind = 0;   // 1 flac, 2 wav, 3 ogg, 4 mp3
    FILE* f = nullptr; drflac* fl = nullptr; drwav wav{}; drmp3 mp3{}; stb_vorbis* ov = nullptr;
    int rate = 0, ch = 0; uint64_t frames = 0;
    bool open(const std::string& path) {
        std::string ext; size_t d = path.rfind('.'); if (d != std::string::npos) ext = path.substr(d + 1);
        for (auto& c : ext) c = (char)tolower((unsigned char)c);
        f = platformFopen(path, "rb"); if (!f) return false;
        if (ext == "flac") {
            fl = drflac_open([](void* u, void* b, size_t n) { return cbRead(u, b, n); },
                             [](void* u, int o, drflac_seek_origin g) -> drflac_bool32 { return cbSeek(u, o, (int)g); },
                             [](void* u, drflac_int64* p) -> drflac_bool32 { int64_t t; if (!cbTell(u, &t)) return 0; *p = t; return 1; }, f, nullptr);
            if (!fl) return fail();
            kind = 1; rate = (int)fl->sampleRate; ch = fl->channels; frames = fl->totalPCMFrameCount;
        } else if (ext == "wav") {
            if (!drwav_init(&wav, [](void* u, void* b, size_t n) { return cbRead(u, b, n); },
                            [](void* u, int o, drwav_seek_origin g) -> drwav_bool32 { return cbSeek(u, o, (int)g); },
                            [](void* u, drwav_int64* p) -> drwav_bool32 { int64_t t; if (!cbTell(u, &t)) return 0; *p = t; return 1; }, f, nullptr)) return fail();
            kind = 2; rate = (int)wav.sampleRate; ch = wav.channels; frames = wav.totalPCMFrameCount;
        } else if (ext == "ogg") {
            int err = 0; ov = stb_vorbis_open_file(f, 0, &err, nullptr);
            if (!ov) return fail();
            stb_vorbis_info in = stb_vorbis_get_info(ov);
            kind = 3; rate = (int)in.sample_rate; ch = in.channels; frames = stb_vorbis_stream_length_in_samples(ov);
        } else if (ext == "mp3") {
            if (!drmp3_init(&mp3, [](void* u, void* b, size_t n) { return cbRead(u, b, n); },
                            [](void* u, int o, drmp3_seek_origin g) -> drmp3_bool32 { return cbSeek(u, o, (int)g); },
                            [](void* u, drmp3_int64* p) -> drmp3_bool32 { int64_t t; if (!cbTell(u, &t)) return 0; *p = t; return 1; }, nullptr, f, nullptr)) return fail();
            kind = 4; rate = (int)mp3.sampleRate; ch = (int)mp3.channels; frames = 0;   // (counted while read)
        } else return fail();
        if (rate < 8000 || rate > 384000 || ch < 1 || ch > 8) { close(); return false; }
        return true;
    }
    bool fail() { if (f) fclose(f); f = nullptr; return false; }
    void close() {
        if (kind == 1 && fl) drflac_close(fl);
        if (kind == 2) drwav_uninit(&wav);
        if (kind == 3 && ov) stb_vorbis_close(ov);
        if (kind == 4) drmp3_uninit(&mp3);
        kind = 0; fl = nullptr; ov = nullptr;
        if (f) fclose(f); f = nullptr;
    }
    bool seek(uint64_t fr) {
        switch (kind) {
            case 1: return drflac_seek_to_pcm_frame(fl, fr);
            case 2: return drwav_seek_to_pcm_frame(&wav, fr);
            case 3: return stb_vorbis_seek(ov, (unsigned)fr) != 0;
            case 4: return drmp3_seek_to_pcm_frame(&mp3, fr);
        }
        return false;
    }
    uint64_t read(uint64_t n, float* out) {
        switch (kind) {
            case 1: return drflac_read_pcm_frames_f32(fl, n, out);
            case 2: return drwav_read_pcm_frames_f32(&wav, n, out);
            case 3: return (uint64_t)stb_vorbis_get_samples_float_interleaved(ov, ch, out, (int)(n * ch));
            case 4: return drmp3_read_pcm_frames_f32(&mp3, n, out);
        }
        return 0;
    }
};

// ---- the envelope: per 10 ms frame, the onset strength and the power
struct Env { std::vector<float> on, pw; };
struct EnvBuilder {
    int hop; double acc = 0, accP = 0; int n = 0; float prev = 0; double lastLog = -30; Env e;
    explicit EnvBuilder(int rate) : hop(std::max(1, rate / 100)) {}
    void push(float x) {
        float d = x - prev; prev = x;
        acc += (double)d * d; accP += (double)x * x;
        if (++n == hop) {
            double lg = std::log(acc / hop + 1e-10);
            e.on.push_back((float)std::max(0.0, lg - lastLog)); e.pw.push_back((float)(accP / hop));
            lastLog = lg; acc = accP = 0; n = 0;
        }
    }
};
static void normalize(std::vector<float>& v) {
    if (v.empty()) return;
    double m = 0; for (float x : v) m += x; m /= v.size();
    double s = 0; for (float x : v) s += (x - m) * (x - m); s = std::sqrt(s / v.size()) + 1e-9;
    for (float& x : v) x = (float)((x - m) / s);
}
// in-place radix-2 FFT
using cd = std::complex<double>;
static void fft(std::vector<cd>& a, bool inv) {
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; i++) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap(a[i], a[j]); }
    for (size_t len = 2; len <= n; len <<= 1) {
        double ang = 2 * M_PI / len * (inv ? 1 : -1); cd wl(std::cos(ang), std::sin(ang));
        for (size_t i = 0; i < n; i += len) { cd w(1); for (size_t j = 0; j < len / 2; j++) { cd u = a[i + j], v = a[i + j + len / 2] * w; a[i + j] = u + v; a[i + j + len / 2] = u - v; w *= wl; } }
    }
    if (inv) for (auto& x : a) x /= (double)n;
}

// ---- state
struct Piece {   // a piece of the game's music
    uint16_t id; std::string name; int rate; uint64_t frames;   // (decoded MP3 frames, from the decoder's frame 0)
    Env env; std::vector<float> ex; uint64_t exAt = 0;          // 0.75 s of it (mono), from frame exAt
};
struct Cand { int file; int k; float score; };
struct Match { int file = -1; int64_t off = 0; int rate = 0; float gain = 1, r = 0; uint64_t frames = 0; };
// (made once and never destroyed: the worker thread waits on them until the program ends - destroying a condition
// variable something waits on blocks the exit)
static std::mutex& g_mu = *new std::mutex; static std::condition_variable& g_cv = *new std::condition_variable;
static std::vector<std::string> g_files;                 // (paths)
static std::unordered_map<uint16_t, Match> g_match;      // ready once the analysis is done
static std::unordered_map<uint16_t, std::shared_ptr<PcmClip>> g_clips;
static std::deque<uint16_t> g_want; static std::unordered_map<uint16_t, bool> g_queued;
static size_t g_bytes = 0, g_budget = 0; static uint32_t g_clock = 0;
static bool g_started = false, g_analyzed = false;
static std::string g_dir, g_cachePath, g_reportPath;

static bool isMusic(const std::string& n) {
    if (n.size() < 5 || n.compare(n.size() - 4, 4, ".mp3") != 0) return false;
    if (n[0] == 'm' && (isdigit((unsigned char)n[1]) || n[1] == '-')) return true;
    return n.compare(0, 7, "credits") == 0 || n == "isaactitleloop.mp3";
}
static std::string baseName(const std::string& p) { size_t s = p.find_last_of("/\\"); return s == std::string::npos ? p : p.substr(s + 1); }
static std::string signature() {   // (the files: names and sizes - the cache is made again when they change)
    std::string s;
    for (auto& p : g_files) { FILE* f = platformFopen(p, "rb"); long sz = -1; if (f) { fseek(f, 0, SEEK_END); sz = ftell(f); fclose(f); } s += baseName(p) + ":" + std::to_string(sz) + ";"; }
    return s;
}

static bool loadCache(const std::string& sig) {
    FILE* f = platformFopen(g_cachePath, "rb"); if (!f) return false;
    char line[4096]; bool ok = false; std::unordered_map<uint16_t, Match> m;
    while (fgets(line, sizeof line, f)) {
        std::string l = line; while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
        if (l.compare(0, 4, "sig ") == 0) ok = l.substr(4) == sig;
        else if (l.compare(0, 6, "piece ") == 0) {
            unsigned id = 0; Match x; long long off = 0; unsigned long long fr = 0;
            if (sscanf(l.c_str() + 6, "%u %d %lld %d %f %f %llu", &id, &x.file, &off, &x.rate, &x.gain, &x.r, &fr) == 7) { x.off = off; x.frames = fr; m[(uint16_t)id] = x; }
        }
    }
    fclose(f);
    if (!ok) return false;
    std::lock_guard<std::mutex> lk(g_mu); g_match = std::move(m);
    return true;
}

// the analysis (worker thread)
static void analyze(const std::string& sig) {
    const double t0 = SDL_GetTicks() / 1000.0;
    // 1. the game's pieces
    std::vector<Piece> pieces;
    std::map<uint16_t, std::string> names;
    for (auto& e : g_movie.exports) names[e.second] = e.first;
    for (auto& kv : names) {
        if (!isMusic(kv.second)) continue;
        CharDef* cd = g_movie.get(kv.first);
        if (!cd || cd->type != CH_SOUND) continue;
        SoundDef* s = (SoundDef*)cd;
        if (s->format != 2) continue;
        std::shared_ptr<const std::vector<uint8_t>> bytes; const uint8_t* data = s->data; size_t size = s->size;
        if (!data) { bytes = soundBytes(s); if (!bytes) continue; data = bytes->data(); size = bytes->size(); }
        drmp3 d; if (!drmp3_init_memory(&d, data, size, nullptr)) continue;
        Piece p; p.id = kv.first; p.name = kv.second; p.rate = (int)d.sampleRate;
        EnvBuilder eb(p.rate); std::vector<float> mono; float buf[4096 * 2];
        for (;;) {
            uint64_t n = drmp3_read_pcm_frames_f32(&d, 4096, buf); if (!n) break;
            for (uint64_t i = 0; i < n; i++) { float x = d.channels > 1 ? (buf[i * 2] + buf[i * 2 + 1]) * 0.5f : buf[i]; mono.push_back(x); eb.push(x); }
        }
        drmp3_uninit(&d);
        p.frames = mono.size();
        if (p.frames < (uint64_t)p.rate) continue;   // (under a second: nothing to find)
        p.env = std::move(eb.e); normalize(p.env.on);
        const uint64_t exLen = std::min<uint64_t>(p.frames, (uint64_t)(p.rate * 0.75));
        p.exAt = p.frames > exLen ? (p.frames - exLen) / 2 : 0;
        p.ex.assign(mono.begin() + p.exAt, mono.begin() + p.exAt + exLen);
        pieces.push_back(std::move(p));
    }
    logf("LAQ: %d pieces of the game's music\n", (int)pieces.size());
    // 2. every file: its envelope, the best places of each piece in it
    std::vector<std::vector<Cand>> cands(pieces.size());
    std::vector<int> fileRate(g_files.size(), 0);
    std::vector<std::vector<float>> filePw(g_files.size());
    for (size_t fi = 0; fi < g_files.size(); fi++) {
        Src src; if (!src.open(g_files[fi])) { logf("LAQ: can't read %s\n", baseName(g_files[fi]).c_str()); continue; }
        fileRate[fi] = src.rate;
        EnvBuilder eb(src.rate); std::vector<float> buf(4096 * src.ch);
        for (;;) {
            uint64_t n = src.read(4096, buf.data()); if (!n) break;
            for (uint64_t i = 0; i < n; i++) { float x = 0; for (int c = 0; c < src.ch; c++) x += buf[i * src.ch + c]; eb.push(x / src.ch); }
        }
        src.close();
        Env fe = std::move(eb.e); filePw[fi] = fe.pw; normalize(fe.on);
        const size_t NF = fe.on.size(); if (NF < 50) continue;
        size_t N = 1; while (N < NF * 2) N <<= 1;
        std::vector<cd> F(N); for (size_t i = 0; i < NF; i++) F[i] = fe.on[i];
        fft(F, false);
        for (size_t pi = 0; pi < pieces.size(); pi++) {
            const auto& pe = pieces[pi].env.on; const size_t NP = pe.size();
            if (NP < 30 || NP > NF + 20) continue;
            std::vector<cd> P(N); for (size_t i = 0; i < NP; i++) P[i] = pe[i];
            fft(P, false);
            for (size_t i = 0; i < N; i++) P[i] = F[i] * std::conj(P[i]);
            fft(P, true);
            // local maxima over k in [0, NF - NP] (a piece may begin a little before the file: down to -20 frames)
            std::vector<std::pair<float, int>> best;
            const int kmax = (int)NF - (int)NP + 20;
            for (int k = -20; k <= kmax; k++) {
                const size_t idx = (size_t)((k % (int)N + (int)N) % (int)N);
                float s = (float)(P[idx].real() / NP);
                if (s < 0.3f) continue;
                best.push_back({s, k});
            }
            std::sort(best.begin(), best.end(), [](auto& a, auto& b) { return a.first > b.first; });
            int taken = 0;
            for (auto& b : best) {
                bool near = false; for (auto& c : cands[pi]) if (c.file == (int)fi && std::abs(c.k - b.second) < 50) near = true;
                if (near) continue;
                cands[pi].push_back({(int)fi, b.second, b.first});
                if (++taken >= 3) break;
            }
        }
    }
    // 3. the exact place: 0.75 s of the piece against the file, sample by sample
    std::unordered_map<uint16_t, Match> out;
    std::string report = "LAQ: where each piece of the game's music was found in your soundtrack files\n\n";
    for (size_t pi = 0; pi < pieces.size(); pi++) {
        Piece& p = pieces[pi];
        std::sort(cands[pi].begin(), cands[pi].end(), [](const Cand& a, const Cand& b) { return a.score > b.score; });
        if (cands[pi].size() > 6) cands[pi].resize(6);
        if (!cands[pi].empty()) { const float lim = cands[pi][0].score * 0.6f; while (cands[pi].back().score < lim) cands[pi].pop_back(); }
        struct Ref { int file; int64_t off; float r; };
        std::vector<Ref> refs;
        for (const Cand& c : cands[pi]) {
            const int fr = fileRate[c.file]; if (!fr) continue;
            const double ratio = (double)fr / p.rate;
            // the excerpt at the file's rate
            const size_t exN = (size_t)(p.ex.size() * ratio);
            std::vector<float> ex(exN);
            for (size_t i = 0; i < exN; i++) { double t = i / ratio; size_t a = (size_t)t; float u = (float)(t - a); ex[i] = a + 1 < p.ex.size() ? p.ex[a] * (1 - u) + p.ex[a + 1] * u : p.ex.back(); }
            const int lagMax = (int)(fr * 0.014);
            const int64_t at = (int64_t)std::llround((c.k * 0.01 + p.exAt / (double)p.rate) * fr);
            const int64_t from = at - lagMax; if (from < 0) continue;
            Src src; if (!src.open(g_files[c.file])) continue;
            if (!src.seek((uint64_t)from)) { src.close(); continue; }
            const size_t W = exN + 2 * lagMax;
            std::vector<float> w(W), buf(4096 * src.ch); size_t got = 0;
            while (got < W) { uint64_t n = src.read(std::min<uint64_t>(4096, W - got), buf.data()); if (!n) break; for (uint64_t i = 0; i < n; i++) { float x = 0; for (int q = 0; q < src.ch; q++) x += buf[i * src.ch + q]; w[got++] = x / src.ch; } }
            src.close();
            if (got < W) continue;
            double ee = 0; for (float x : ex) ee += (double)x * x;
            if (ee < 1e-6) continue;
            // every lag at once (FFT), normalized by the window's energy at each lag (running sums)
            size_t N = 1; while (N < W + exN) N <<= 1;
            std::vector<cd> A(N), B(N);
            for (size_t i = 0; i < W; i++) A[i] = w[i];
            for (size_t i = 0; i < exN; i++) B[i] = ex[i];
            fft(A, false); fft(B, false);
            for (size_t i = 0; i < N; i++) A[i] *= std::conj(B[i]);
            fft(A, true);
            std::vector<double> cs(W + 1, 0); for (size_t i = 0; i < W; i++) cs[i + 1] = cs[i] + (double)w[i] * w[i];
            float bestR = -1; int bestL = 0;
            for (int l = 0; l <= 2 * lagMax; l++) {
                double yy = cs[l + exN] - cs[l];
                float r = (float)(A[l].real() / std::sqrt(ee * yy + 1e-12));
                if (r > bestR) { bestR = r; bestL = l; }
            }
            const int64_t exAtFile = from + bestL;
            refs.push_back({c.file, exAtFile - (int64_t)std::llround(p.exAt * ratio), bestR});
        }
        float top = -1; for (auto& r : refs) top = std::max(top, r.r);
        const Ref* pick = nullptr;
        for (auto& r : refs) if (r.r >= 0.7f && r.r >= top - 0.03f && (!pick || r.file < pick->file || (r.file == pick->file && r.off < pick->off))) pick = &r;
        // (the same recording at its first place in its file; a loop found twice in its song: where it first plays)
        char ln[600];
        if (!pick) { snprintf(ln, sizeof ln, "%-20s not found%s\n", p.name.c_str(), refs.empty() ? "" : " (nothing alike enough)"); report += ln; continue; }
        Match m; m.file = pick->file; m.off = pick->off; m.rate = fileRate[pick->file]; m.r = pick->r;
        m.frames = (uint64_t)std::ceil(p.frames * (double)m.rate / p.rate);
        // loudness: the piece's power against the file's there (10 ms frames)
        const auto& fp = filePw[pick->file]; double a = 0, b = 0;
        const int64_t k0 = (int64_t)std::llround(pick->off * 100.0 / m.rate);
        for (size_t i = 0; i < p.env.pw.size(); i++) { int64_t j = k0 + (int64_t)i; if (j < 0 || j >= (int64_t)fp.size()) continue; a += p.env.pw[i]; b += fp[j]; }
        m.gain = b > 0 ? (float)std::max(0.25, std::min(4.0, std::sqrt(a / b))) : 1.f;
        out[p.id] = m;
        snprintf(ln, sizeof ln, "%-20s %s at %.3f s (alike %.3f, volume x%.2f)\n", p.name.c_str(), baseName(g_files[m.file]).c_str(), m.off / (double)m.rate, m.r, m.gain);
        report += ln;
    }
    // the cache, and a report for the player
    if (FILE* f = platformFopen(g_cachePath, "wb")) {
        fprintf(f, "laq 1\nsig %s\n", sig.c_str());
        for (auto& kv : out) fprintf(f, "piece %u %d %lld %d %.5f %.4f %llu\n", kv.first, kv.second.file, (long long)kv.second.off, kv.second.rate, kv.second.gain, kv.second.r, (unsigned long long)kv.second.frames);
        fclose(f);
    }
    if (FILE* f = platformFopen(g_reportPath, "wb")) { fputs(report.c_str(), f); fclose(f); }
    logf("LAQ: %d of %d pieces of music found in %d files (%.1f s)\n", (int)out.size(), (int)pieces.size(), (int)g_files.size(), SDL_GetTicks() / 1000.0 - t0);
    std::lock_guard<std::mutex> lk(g_mu); g_match = std::move(out);
}

// a piece's stretch of its file, decoded (stereo int16, its loudness matched)
static std::shared_ptr<PcmClip> decodeClip(const Match& m) {
    Src src; if (!src.open(g_files[m.file])) return nullptr;
    auto clip = std::make_shared<PcmClip>(); clip->ch = 2; clip->rate = m.rate; clip->base = 0; clip->frames = m.frames;
    clip->s.assign((size_t)m.frames * 2, 0);
    uint64_t dst = 0;
    if (m.off < 0) dst = (uint64_t)(-m.off);   // (starts before the file: silence first)
    else if (!src.seek((uint64_t)m.off)) { src.close(); return nullptr; }
    std::vector<float> buf(4096 * src.ch);
    while (dst < m.frames) {
        uint64_t n = src.read(std::min<uint64_t>(4096, m.frames - dst), buf.data()); if (!n) break;
        for (uint64_t i = 0; i < n; i++) {
            float l = buf[i * src.ch], r = src.ch > 1 ? buf[i * src.ch + 1] : l;
            l *= m.gain; r *= m.gain;
            clip->s[(dst + i) * 2] = (int16_t)std::max(-32768.f, std::min(32767.f, l * 32767.f));
            clip->s[(dst + i) * 2 + 1] = (int16_t)std::max(-32768.f, std::min(32767.f, r * 32767.f));
        }
        dst += n;
    }
    src.close();
    return clip;
}

static void worker(std::string sig) {
    SDL_SetThreadPriority(SDL_THREAD_PRIORITY_LOW);
    if (!loadCache(sig)) analyze(sig);
    { std::lock_guard<std::mutex> lk(g_mu); g_analyzed = true; }
    for (;;) {
        uint16_t id; Match m;
        {
            std::unique_lock<std::mutex> lk(g_mu);
            g_cv.wait(lk, [] { return !g_want.empty(); });
            id = g_want.front(); g_want.pop_front();
            auto it = g_match.find(id);
            if (it == g_match.end() || g_clips.count(id)) { g_queued.erase(id); continue; }
            m = it->second;
        }
        auto clip = decodeClip(m);
        std::lock_guard<std::mutex> lk(g_mu);
        g_queued.erase(id);
        if (!clip) { g_match.erase(id); continue; }   // (unreadable now: the game's own from now on)
        clip->lastUse = ++g_clock;
        g_bytes += clip->s.size() * 2; g_clips[id] = clip;
        while (g_bytes > g_budget && g_clips.size() > 1) {   // (least recently played out; one playing stays alive)
            auto old = g_clips.end();
            for (auto it = g_clips.begin(); it != g_clips.end(); ++it) if (it->first != id && (old == g_clips.end() || it->second->lastUse < old->second->lastUse)) old = it;
            if (old == g_clips.end()) break;
            g_bytes -= old->second->s.size() * 2; g_clips.erase(old);
        }
    }
}

// (under g_mu) a piece wanted: queued, with the other pieces of its file (its loop after its intro...)
static void want(uint16_t id) {
    auto it = g_match.find(id); if (it == g_match.end()) return;
    auto add = [](uint16_t i) { if (!g_clips.count(i) && !g_queued[i]) { g_queued[i] = true; g_want.push_back(i); } };
    add(id);
    for (auto& kv : g_match) if (kv.second.file == it->second.file && kv.first != id) add(kv.first);
    g_cv.notify_one();
}
}  // namespace laq

// mods: the LAQ mod is on (mods/LAQ: the files)
void laqStart(const std::string& dir, const std::string& saveDir, const std::string& gameTag) {
    using namespace laq;
    if (g_started) return;
    g_started = true;
    g_dir = dir; g_cachePath = saveDir + "laq_" + gameTag + ".txt"; g_reportPath = dir + "found_" + gameTag + ".txt";
    g_budget = (kIsSwitch ? 96u : 320u) << 20;   // (decoded pieces: about 16 MB a song's loop)
    std::vector<std::string> names;
    platformListDir(dir, names);
    std::sort(names.begin(), names.end());
    for (auto& n : names) {
        size_t d = n.rfind('.'); if (d == std::string::npos) continue;
        std::string e = n.substr(d + 1); for (auto& c : e) c = (char)tolower((unsigned char)c);
        if (e == "flac" || e == "wav" || e == "ogg" || e == "mp3") g_files.push_back(dir + n);
    }
    if (g_files.empty()) { logf("LAQ: no soundtrack files in %s (FLAC, WAV, Ogg or MP3): the game's own music\n", dir.c_str()); return; }
    logf("LAQ: %d soundtrack files\n", (int)g_files.size());
    std::thread(worker, signature()).detach();
}
// soundStart: the decoded stretch of the player's file for this piece, if ready (else asked for: the game's MP3 plays,
// and laqTick moves the channel over when it is)
static std::shared_ptr<PcmClip> laqClip(const SoundDef* s) {
    using namespace laq;
    if (!g_started || !s) return nullptr;
    std::lock_guard<std::mutex> lk(g_mu);
    if (!g_analyzed) return nullptr;
    auto it = g_clips.find(s->id);
    if (it != g_clips.end()) {
        it->second->lastUse = ++g_clock; want(s->id);
        static const bool log = getenv("ISAAC_LAQLOG") != nullptr;
        if (log) logf("[laq] %u: sound %d plays from the file\n", g_player.tick, (int)s->id);
        return it->second;
    }
    want(s->id);
    return nullptr;
}
// every tick (the LAQ mod): channels playing a piece with the game's MP3 whose stretch is now ready go over to it
void laqTick() {
    using namespace laq;
    if (!g_started) return;
    for (auto& c : g_chans) {
        if (!c.active.load(std::memory_order_acquire) || !c.def || c.pcm) continue;
        std::shared_ptr<PcmClip> clip;
        {
            std::lock_guard<std::mutex> lk(g_mu);
            auto it = g_clips.find(c.def->id); if (it == g_clips.end()) continue;
            clip = it->second; clip->lastUse = ++g_clock;
        }
        std::lock_guard<std::mutex> lk(c.m);
        if (!c.active || c.pcm || !c.decOk || c.stream) continue;
        const double ratio = (double)clip->rate / c.srcRate;
        const double cur = (double)c.dec.currentPCMFrame - c.bufLen + c.pos;   // (the frame being heard)
        const uint64_t at = (uint64_t)std::max(0.0, std::llround(cur * ratio) * 1.0);
        drmp3_uninit(&c.dec); c.bytes.reset(); c.rec.reset();
        c.pcm = clip; c.pcmPos = std::min<uint64_t>(at, clip->frames);
        c.srcRate = clip->rate; c.srcCh = clip->ch;
        c.skip = (uint64_t)std::llround(c.skip * ratio); c.startFrame = (uint64_t)std::llround(c.startFrame * ratio);
        c.framesConsumed = c.pcmPos >= c.startFrame ? c.pcmPos - c.startFrame : c.pcmPos >= c.skip ? c.pcmPos - c.skip : 0;
        c.bufLen = 0; c.pos = 0; c.eof = false;
        c.posPub = (double)c.framesConsumed; c.curPub = (double)c.pcmPos;
        static const bool log = getenv("ISAAC_LAQLOG") != nullptr;
        if (log) logf("[laq] %u: sound %d goes over to the file at frame %llu\n", g_player.tick, (int)c.def->id, (unsigned long long)c.pcmPos);
    }
}
#else
void laqStart(const std::string&, const std::string&, const std::string&) {}
void laqTick() {}
#endif
