#include "RainSurface.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <utility>

namespace weather_glass::sim {
namespace {

constexpr std::uint32_t ColorBody = (109U << 16U) | (133U << 8U) | 189U;
constexpr std::uint32_t ColorLight = (232U << 16U) | (240U << 8U) | 255U;
constexpr std::uint32_t ColorDark = (60U << 16U) | (88U << 8U) | 166U;
constexpr std::size_t MaxDropsPerPanel = 8192;

constexpr std::array<std::array<const char*, 8>, 9> ShapeRows{{
    {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr},
    {"B", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr},
    {"LB", "BD", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr},
    {".L.", "LBB", ".D.", nullptr, nullptr, nullptr, nullptr, nullptr},
    {".LB.", "LBBB", "BBBB", ".DD.", nullptr, nullptr, nullptr, nullptr},
    {".LBB.", "LBBBB", "BBBBB", "BBBBB", ".DDD.", nullptr, nullptr, nullptr},
    {"..LB..", ".LBBB.", "LBBBBB", "BBBBBB", ".BBBD.", "..DD..", nullptr, nullptr},
    {"..LBB..", ".LBBBB.", "LBBBBBB", "BBBBBBB", "BBBBBBD", ".BBBBD.", "..DDD..", nullptr},
    {"..LLBB..", ".LBBBBB.", "LBBBBBBB", "BBBBBBBB", "BBBBBBBB", "BBBBBBBD", ".BBBBBD.", "..DDDD.."}
}};

struct PixelShapeCell { int x; int y; int shade; };

const std::vector<PixelShapeCell>& shapeFor(int size) {
    static const std::array<std::vector<PixelShapeCell>, 9> shapes = [] {
        std::array<std::vector<PixelShapeCell>, 9> result;
        for (int shape = 1; shape < 9; ++shape) {
            for (int y = 0; y < 8 && ShapeRows[static_cast<std::size_t>(shape)][static_cast<std::size_t>(y)]; ++y) {
                const char* row = ShapeRows[static_cast<std::size_t>(shape)][static_cast<std::size_t>(y)];
                for (int x = 0; row[x] != '\\0'; ++x) {
                    const char ch = row[x];
                    if (ch == 'L') result[static_cast<std::size_t>(shape)].push_back({x, y, 1});
                    else if (ch == 'D') result[static_cast<std::size_t>(shape)].push_back({x, y, 2});
                    else if (ch == 'B') result[static_cast<std::size_t>(shape)].push_back({x, y, 0});
                }
            }
        }
        return result;
    }();
    static const std::vector<PixelShapeCell> empty;
    return size >= 1 && size < static_cast<int>(shapes.size())
        ? shapes[static_cast<std::size_t>(size)] : empty;
}

inline int floorMod(int value, int modulus) noexcept {
    const int rem = value % modulus;
    return rem < 0 ? rem + modulus : rem;
}

} // namespace

RainDetail RainDetail::of(int pixels) noexcept {
    if (pixels >= 64) {
        return {64, {0.30f, 0.28f, 0.22f, 0.12f, 0.06f, 0.02f}, 6, 7, 7, 3, 6, 3, 26.0f, 240};
    }
    if (pixels <= 16) {
        return {16, {0.62f, 0.38f, 0.0f, 0.0f, 0.0f, 0.0f}, 2, 2, 2, 1, 2, 1, 6.0f, 50};
    }
    return {32, {0.45f, 0.35f, 0.15f, 0.05f, 0.0f, 0.0f}, 4, 5, 5, 2, 4, 2, 12.0f, 110};
}

struct RainSurface::Drop {
    float x{};
    float y{};
    int size{1};
    float water{};
    bool running{};
    float speed{};
    float budget{};
    bool bright{};
    int life{-1};
    int seed{};
    int runAt{};
    float pace{1.0f};
    int paceTicks{};
    float lean{};
    float leanLeft{};
    int jitter{};
    int jitterLeft{};
    bool gone{};
    int dryTicks{-1};
    int dryTotal{};
};

struct RainSurface::Trickle {
    int x{};
    float y{};
    int width{1};
    float speed{};
    float left{};
    float nextStep{};
};

struct RainSurface::Panel {
    RainSurface& owner;
    JavaRandom random;
    const int w;
    const int px;
    const int h;
    const int first;
    const RainDetail& d;
    const float k;
    std::vector<float> trail;
    std::vector<int> wetPixels;
    std::vector<Drop> drops;
    std::vector<Trickle> trickles;
    std::vector<std::vector<std::size_t>> cells;
    std::vector<float> alpha;
    std::vector<std::uint32_t> color;
    std::vector<int> drawn;
    float dropCarry{};
    float trickleCarry{};
    float beadCarry{};
    bool trailLeft{};
    bool renderedEmpty{};
    bool panelChanged{};
    float share{1.0f};
    float lean{};

    Panel(RainSurface& parent, int panelIndex)
        : owner(parent),
          random(24301LL + 7919LL * panelIndex + parent.detail_.width),
          w(parent.detail_.width * 4),
          px(parent.detail_.width),
          h(parent.detail_.width * 4),
          first(panelIndex * 4),
          d(parent.detail_),
          k(parent.detail_.scale()),
          trail(static_cast<std::size_t>(w * h), 0.0f),
          wetPixels(),
          drops(),
          trickles(),
          cells(static_cast<std::size_t>(w / 16)),
          alpha(static_cast<std::size_t>(w * h), 0.0f),
          color(static_cast<std::size_t>(w * h), ColorBody),
          drawn() {
        wetPixels.reserve(static_cast<std::size_t>(w * h));
        drops.reserve(MaxDropsPerPanel);
        trickles.reserve(static_cast<std::size_t>(120.0f * k * 3.0f + 8.0f));
        drawn.reserve(static_cast<std::size_t>(w * h));
        for (int strip = 0; strip < 4; ++strip) {
            auto& pixels = owner.strips_[static_cast<std::size_t>(first + strip)];
            pixels.assign(static_cast<std::size_t>(px * h * 4), 0);
        }
    }

    float range(float min, float max) noexcept { return min + random.nextFloat() * (max - min); }
    float wrapY(float value) const noexcept {
        value = std::fmod(value, static_cast<float>(h));
        return value < 0.0f ? value + static_cast<float>(h) : value;
    }
    float deltaY(float a, float b) const noexcept {
        float diff = b - a;
        if (diff > static_cast<float>(h) * 0.5f) diff -= static_cast<float>(h);
        else if (diff < -static_cast<float>(h) * 0.5f) diff += static_cast<float>(h);
        return diff;
    }
    float wrapX(float value) const noexcept {
        value = std::fmod(value, static_cast<float>(w));
        return value < 0.0f ? value + static_cast<float>(w) : value;
    }
    float deltaX(float a, float b) const noexcept {
        float diff = b - a;
        if (diff > static_cast<float>(w) * 0.5f) diff -= static_cast<float>(w);
        else if (diff < -static_cast<float>(w) * 0.5f) diff += static_cast<float>(w);
        return diff;
    }
    int cell(float x) const noexcept {
        return std::min(static_cast<int>(cells.size()) - 1, static_cast<int>(x / 16.0f));
    }
    int at(int x, int y) const noexcept {
        return floorMod(y, h) * w + floorMod(x, w);
    }

    void sortCells() {
        for (auto& bucket : cells) bucket.clear();
        for (std::size_t i = 0; i < drops.size(); ++i) {
            const auto& drop = drops[i];
            if (drop.running || drop.gone) continue;
            cells[static_cast<std::size_t>(cell(drop.x))].push_back(i);
        }
    }

    void wet(int x, int y, float value) {
        const int index = at(x, y);
        auto& current = trail[static_cast<std::size_t>(index)];
        if (current <= 0.0f) wetPixels.push_back(index);
        current = std::max(current, value);
        trailLeft = true;
    }

    bool overlap(const Drop& a, const Drop& b) const noexcept {
        const float dx = deltaX(a.x, b.x);
        const float dy = deltaY(a.y, b.y);
        const float reach = static_cast<float>(a.size + b.size) * 0.5f * 0.85f;
        return dx * dx + dy * dy < reach * reach;
    }

    void merge(Drop& into, const Drop& other) {
        const float a = into.water > 0.0f ? into.water : static_cast<float>(into.size * into.size);
        const float b = other.water > 0.0f ? other.water : static_cast<float>(other.size * other.size);
        const float shareOfOther = b / (a + b);
        into.x = wrapX(into.x + deltaX(into.x, other.x) * shareOfOther);
        into.y = wrapY(into.y + deltaY(into.y, other.y) * shareOfOther);
        into.water = a + b;
        const int merged = static_cast<int>(std::lround(std::sqrt(into.water)));
        into.dryTicks = -1;
        if (into.runAt == 0) into.runAt = d.runSize;
        if (into.running) {
            into.size = std::min(d.runMax, merged);
            into.budget += 10.0f * k;
            into.speed = std::min(into.speed * 1.08f, (owner.flat_ ? 4.0f : 45.0f) * k);
            return;
        }
        into.size = std::min(d.maxSize, merged);
        if (into.size < into.runAt) return;
        if (owner.flat_) {
            into.running = true;
            into.speed = range(1.2f, 2.4f) * k;
            into.budget = range(40.0f, 100.0f) * k;
        } else {
            into.running = true;
            into.size = d.runStart + (random.nextFloat() < 0.4f ? 1 : 0);
            into.water = static_cast<float>(into.size * into.size);
            into.speed = range(14.0f, 30.0f) * k;
            into.budget = range(20.0f, 60.0f) * k;
        }
        into.pace = 1.0f;
        into.paceTicks = 0;
        into.leanLeft = 0.0f;
    }

    void land(bool room) {
        const float r = random.nextFloat();
        int size = 1;
        float cumulative = d.sizeWeights[0];
        while (size < d.weightCount && r >= cumulative) {
            cumulative += d.sizeWeights[static_cast<std::size_t>(size)];
            ++size;
        }
        Drop drop;
        drop.size = size;
        drop.x = range(0.0f, static_cast<float>(w));
        drop.y = range(0.0f, static_cast<float>(h));
        drop.bright = random.nextBoolean();
        drop.seed = static_cast<int>(random.next(32));
        const float runRoll = random.nextFloat();
        drop.runAt = std::min(d.maxSize, d.runSize - (runRoll < 0.1f ? 1 : 0));
        const int c = cell(drop.x);
        for (int dc = -1; dc <= 1; ++dc) {
            const auto& bucket = cells[static_cast<std::size_t>(floorMod(c + dc, static_cast<int>(cells.size())))];
            for (const std::size_t index : bucket) {
                if (index >= drops.size()) continue;
                Drop& other = drops[index];
                if (other.running || other.gone || !overlap(other, drop)) continue;
                merge(other, drop);
                return;
            }
        }
        if (room && drops.size() < MaxDropsPerPanel) drops.push_back(drop);
    }

    int runnerHeight(const Drop& drop) const noexcept {
        return drop.size + static_cast<int>(std::lround(static_cast<float>(drop.size) * 0.25f * std::min(1.0f, drop.pace)));
    }

    void leaveTrail(Drop& drop, int row) {
        if (--drop.jitterLeft <= 0) {
            drop.jitter = random.nextInt(3) - 1;
            drop.jitterLeft = static_cast<int>(std::lround(static_cast<float>(4 + random.nextInt(8)) * k));
        }
        const int width = std::max(1, static_cast<int>(std::lround(static_cast<float>(drop.size) * 0.55f)) + drop.jitter);
        const float wetness = 1.0f + 0.12f * static_cast<float>(width - 1);
        const int left = static_cast<int>(std::lround(drop.x - static_cast<float>(width - 1) * 0.5f));
        const int y = row - drop.size / 2;
        for (int i = 0; i < width; ++i) {
            const bool edge = width >= 3 && (i == 0 || i == width - 1);
            wet(left + i, y, edge ? wetness * 0.6f : wetness);
        }
    }

    void run(Drop& drop, bool raining) {
        if (--drop.paceTicks <= 0) {
            if (random.nextFloat() < 0.22f) {
                drop.pace = 0.0f;
                drop.paceTicks = 3 + random.nextInt(10);
            } else {
                drop.pace = range(0.45f, 1.5f);
                drop.paceTicks = 4 + random.nextInt(12);
            }
        }
        const float move = drop.speed * drop.pace * 0.05f * (raining ? 1.0f : 0.8f) * (owner.flat_ ? owner.slide_ : 1.0f);
        const int fromRow = static_cast<int>(std::floor(drop.y));
        drop.y += move;
        const int toRow = static_cast<int>(std::floor(drop.y));
        for (int row = fromRow + 1; row <= toRow; ++row) {
            drop.leanLeft -= 1.0f;
            if (drop.leanLeft <= 0.0f) {
                drop.lean = std::clamp(range(-0.3f, 0.3f) + 0.7f * lean, -0.9f, 0.9f);
                drop.leanLeft = range(6.0f, 20.0f) * k;
            }
            drop.x = wrapX(drop.x + drop.lean);
            leaveTrail(drop, row);
            if (random.nextFloat() < (0.02f + 0.01f * static_cast<float>(drop.size)) / k &&
                drops.size() < MaxDropsPerPanel - 1) {
                Drop tiny;
                tiny.size = 1;
                const int half = std::max(1, static_cast<int>(std::lround(static_cast<float>(drop.size) * 0.3f)));
                tiny.x = wrapX(static_cast<float>(static_cast<int>(std::lround(drop.x)) + (random.nextBoolean() ? half : -half)));
                tiny.y = wrapY(static_cast<float>(row - runnerHeight(drop)));
                tiny.bright = random.nextBoolean();
                tiny.runAt = d.runSize;
                drops.push_back(tiny);
            }
            drop.budget -= 1.0f;
            if (drop.budget > 0.0f) continue;
            --drop.size;
            drop.water = static_cast<float>(drop.size * drop.size);
            drop.budget = range(20.0f, 60.0f) * k;
            if (drop.size >= d.runStop) continue;
            drop.running = false;
            drop.size = std::max(1, drop.size);
            drop.water = static_cast<float>(drop.size * drop.size);
            break;
        }
        drop.y = wrapY(drop.y);
        const int c = cell(drop.x);
        for (int dc = -1; dc <= 1; ++dc) {
            const auto& bucket = cells[static_cast<std::size_t>(floorMod(c + dc, static_cast<int>(cells.size())))];
            for (const std::size_t index : bucket) {
                if (index >= drops.size()) continue;
                Drop& other = drops[index];
                if (&other == &drop || other.running || other.gone || !overlap(drop, other)) continue;
                other.gone = true;
                merge(drop, other);
            }
        }
    }

    void dry(bool raining) {
        for (std::size_t i = drops.size(); i-- > 0;) {
            Drop& drop = drops[i];
            if (drop.life >= 0 && --drop.life <= 0) {
                drops.erase(drops.begin() + static_cast<std::ptrdiff_t>(i));
                continue;
            }
            if (raining) {
                drop.dryTicks = -1;
                continue;
            }
            if (drop.running) continue;
            if (drop.dryTicks < 0) {
                drop.dryTicks = drop.dryTotal = static_cast<int>(20.0f * (6.0f + 20.0f * static_cast<float>(drop.size) /
                    static_cast<float>(d.maxSize) * range(0.7f, 1.0f)));
                continue;
            }
            if (--drop.dryTicks <= 0) drops.erase(drops.begin() + static_cast<std::ptrdiff_t>(i));
        }
    }

    void fadeTrail(float seconds) {
        if (!trailLeft) return;
        const float step = 0.05f / seconds;
        std::size_t left = 0;
        for (const int index : wetPixels) {
            const float t = std::max(0.0f, trail[static_cast<std::size_t>(index)] - step);
            trail[static_cast<std::size_t>(index)] = t;
            if (t > 0.0f) wetPixels[left++] = index;
        }
        wetPixels.resize(left);
        trailLeft = left > 0;
    }

    void tickDrops(float rain, float amount) {
        const bool raining = rain > 0.05f;
        const float strength = std::min(rain, 1.4f);
        sortCells();
        if (raining) {
            dropCarry += d.dropsPerSecond * 4.0f * amount * strength * share *
                         ownerCatchUp * 0.05f;
            const int cap = static_cast<int>(static_cast<float>(d.maxDrops * 4) * amount * strength * share);
            while (dropCarry >= 1.0f) {
                dropCarry -= 1.0f;
                land(drops.size() < static_cast<std::size_t>(std::max(0, cap)));
            }
        }
        for (std::size_t i = 0; i < drops.size(); ++i) {
            Drop& drop = drops[i];
            if (!drop.running) continue;
            if (!raining) drop.budget = std::min(drop.budget, 6.0f * k);
            run(drop, raining);
        }
        drops.erase(std::remove_if(drops.begin(), drops.end(), [](const Drop& d0) { return d0.gone; }), drops.end());
        dry(raining);
        fadeTrail(1.6f);
    }

    void startTrickle() {
        Trickle t;
        t.width = random.nextFloat() < 0.85f ? 1 : 2;
        t.x = random.nextInt(w);
        t.y = range(0.0f, static_cast<float>(h));
        t.speed = range(30.0f, 80.0f) * k * (1.0f + 0.25f * static_cast<float>(t.width - 1));
        t.left = range(10.0f, 44.0f) * k;
        t.nextStep = range(10.0f, 18.0f) * k;
        trickles.push_back(t);
    }

    void tickStreaks(float rain, float amount) {
        const bool raining = rain > 0.05f;
        const float strength = std::min(rain, 1.4f);
        if (raining) {
            trickleCarry += 20.0f * k * amount * strength * share * 0.05f;
            while (trickleCarry >= 1.0f) {
                trickleCarry -= 1.0f;
                if (static_cast<float>(trickles.size()) < 120.0f * k * amount) startTrickle();
            }
            beadCarry += 9.6f * k * k * amount * strength * share * 0.05f;
            while (beadCarry >= 1.0f) {
                beadCarry -= 1.0f;
                if (static_cast<float>(drops.size()) >= 96.0f * k * k * amount * strength ||
                    drops.size() >= MaxDropsPerPanel) continue;
                Drop bead;
                bead.size = k > 1.0f && random.nextFloat() < 0.3f ? 2 : 1;
                bead.x = range(0.0f, static_cast<float>(w));
                bead.y = range(0.0f, static_cast<float>(h));
                bead.bright = true;
                drops.push_back(bead);
            }
        }
        for (std::size_t i = trickles.size(); i-- > 0;) {
            Trickle& t = trickles[i];
            const int fromRow = static_cast<int>(std::floor(t.y));
            t.y += t.speed * 0.05f;
            const int toRow = static_cast<int>(std::floor(t.y));
            for (int row = fromRow + 1; row <= toRow && t.left > 0.0f; ++row) {
                for (int dx = 0; dx < t.width; ++dx) wet(t.x + dx, row, 1.0f);
                t.left -= 1.0f;
                t.nextStep -= 1.0f;
                if (t.nextStep <= 0.0f) {
                    const float wind = std::abs(lean);
                    if (random.nextFloat() < 0.45f + 0.5f * wind) {
                        const bool right = random.nextFloat() < 0.5f +
                            0.5f * std::copysign(1.0f, lean) * std::min(1.0f, wind * 1.5f);
                        t.x = floorMod(t.x + (right ? 1 : -1), w);
                    }
                    t.nextStep = range(10.0f, 18.0f) * k * (1.0f - 0.7f * std::min(1.0f, wind));
                }
            }
            t.y = wrapY(t.y);
            if (t.left > 0.0f) continue;
            const Trickle finished = t;
            trickles.erase(trickles.begin() + static_cast<std::ptrdiff_t>(i));
            if (drops.size() < MaxDropsPerPanel) {
                Drop bead;
                bead.size = finished.width;
                bead.x = wrapX(static_cast<float>(finished.x) + static_cast<float>(finished.width - 1) * 0.5f);
                bead.y = finished.y;
                bead.bright = true;
                bead.life = static_cast<int>(range(40.0f, 100.0f));
                drops.push_back(bead);
            }
        }
        dry(raining);
        fadeTrail(2.4f);
    }

    void put(int x, int y, std::uint32_t c, float a) {
        const int index = at(x, y);
        if (a > alpha[static_cast<std::size_t>(index)]) {
            if (alpha[static_cast<std::size_t>(index)] <= 0.0f) drawn.push_back(index);
            alpha[static_cast<std::size_t>(index)] = a;
            color[static_cast<std::size_t>(index)] = c;
        }
    }

    void drawRunner(const Drop& drop) {
        const int width = drop.size;
        const int height = runnerHeight(drop);
        const int top = static_cast<int>(std::lround(drop.y + static_cast<float>(width - 1) * 0.5f)) - height + 1;
        for (int j = 0; j < height; ++j) {
            const float t = (static_cast<float>(j) + 0.5f) / static_cast<float>(height);
            const float u = (t - 0.65f) / 0.35f;
            const float f = t < 0.65f
                ? 0.35f + 0.65f * std::sin((t / 0.65f) * 1.57079632679f)
                : std::sqrt(1.0f - u * u * 0.64f);
            const float half = static_cast<float>(width) * 0.5f * f;
            const float shift = (static_cast<float>((static_cast<unsigned>(drop.seed) >> ((j % 16) * 2)) & 3U) - 1.5f) * 0.22f;
            const int left = static_cast<int>(std::lround(drop.x - half + shift));
            const int right = std::max(left, static_cast<int>(std::lround(drop.x + half + shift)) - 1);
            for (int x = left; x <= right; ++x) {
                if ((j == height - 1 && (px > 16 || x == right)) || (t > 0.7f && x == right && right > left)) {
                    put(x, top + j, ColorDark, 0.9f);
                } else if (x == left && right > left && t > 0.2f && t < 0.62f) {
                    put(x, top + j, ColorLight, 0.95f);
                } else {
                    put(x, top + j, ColorBody, 0.6f);
                }
            }
        }
    }

    void write(int index, std::uint32_t c, int a) {
        const int x = index % w;
        const int y = index / w;
        const int stripIndex = first + x / px;
        const int localX = x % px;
        auto& strip = owner.strips_[static_cast<std::size_t>(stripIndex)];
        const std::size_t offset = (static_cast<std::size_t>(y) * static_cast<std::size_t>(px) +
                                    static_cast<std::size_t>(localX)) * 4U;
        strip[offset] = static_cast<std::uint8_t>((c >> 16U) & 255U);
        strip[offset + 1] = static_cast<std::uint8_t>((c >> 8U) & 255U);
        strip[offset + 2] = static_cast<std::uint8_t>(c & 255U);
        strip[offset + 3] = static_cast<std::uint8_t>(std::clamp(a, 0, 255));
        owner.changed_[static_cast<std::size_t>(stripIndex)] = true;
    }

    bool render(RainStyle style) {
        for (const int index : drawn) {
            alpha[static_cast<std::size_t>(index)] = 0.0f;
            write(index, ColorBody, 0);
        }
        drawn.clear();
        const bool streaks = style == RainStyle::Streaks;
        for (const int index : wetPixels) {
            const float t = trail[static_cast<std::size_t>(index)];
            if (t <= 0.02f) continue;
            const float wetness = std::min(1.0f, t);
            alpha[static_cast<std::size_t>(index)] = streaks ? 0.22f + 0.4f * wetness : 0.12f + 0.24f * wetness;
            color[static_cast<std::size_t>(index)] = ColorBody;
            drawn.push_back(index);
        }
        for (const Drop& drop : drops) {
            int size = drop.size;
            if (drop.dryTicks >= 0) {
                size = std::max(1, static_cast<int>(std::ceil(static_cast<float>(size) *
                    std::min(1.0f, static_cast<float>(drop.dryTicks) / (static_cast<float>(drop.dryTotal) * 0.6f)))));
            }
            if (streaks) {
                const int x = static_cast<int>(std::lround(drop.x - static_cast<float>(size - 1) * 0.5f));
                const int y = static_cast<int>(std::floor(drop.y));
                for (int dx = 0; dx < size; ++dx) {
                    put(x + dx, y, dx == 0 ? ColorLight : ColorBody, 0.8f);
                    put(x + dx, y + 1, ColorDark, 0.6f);
                }
                continue;
            }
            if (drop.running) {
                drawRunner(drop);
                continue;
            }
            if (size == 1) {
                put(static_cast<int>(std::lround(drop.x)), static_cast<int>(std::floor(drop.y)),
                    drop.bright ? ColorLight : ColorBody, drop.bright ? 0.85f : 0.65f);
                continue;
            }
            size = std::min(size, 8);
            const int left = static_cast<int>(std::lround(drop.x - static_cast<float>(size - 1) * 0.5f));
            const int top = static_cast<int>(std::lround(drop.y - static_cast<float>(size - 1) * 0.5f));
            if (size == 2 && px <= 16) {
                static constexpr PixelShapeCell small16[]{{0, 0, 1}, {1, 0, 0}, {0, 1, 0}, {1, 1, 2}};
                for (const auto& cell0 : small16) {
                    const auto c = cell0.shade == 1 ? ColorLight : (cell0.shade == 2 ? ColorDark : ColorBody);
                    const float a = cell0.shade == 1 ? 0.95f : (cell0.shade == 2 ? 0.9f : 0.6f);
                    put(left + cell0.x, top + cell0.y, c, a);
                }
            } else {
                for (const auto& cell0 : shapeFor(size)) {
                    const auto c = cell0.shade == 1 ? ColorLight : (cell0.shade == 2 ? ColorDark : ColorBody);
                    const float a = cell0.shade == 1 ? 0.95f : (cell0.shade == 2 ? 0.9f : 0.6f);
                    put(left + cell0.x, top + cell0.y, c, a);
                }
            }
        }
        for (const Trickle& t : trickles) {
            const int y = static_cast<int>(std::floor(t.y));
            for (int dx = 0; dx < t.width; ++dx) {
                put(t.x + dx, y, dx == 0 ? ColorLight : ColorBody, 0.9f);
                put(t.x + dx, y + 1, ColorDark, 0.75f);
            }
        }
        for (const int index : drawn) {
            const auto a = static_cast<int>(std::lround(alpha[static_cast<std::size_t>(index)] * 255.0f));
            write(index, color[static_cast<std::size_t>(index)], a);
        }
        panelChanged = !drawn.empty();
        return panelChanged;
    }

    void clear() {
        drops.clear();
        trickles.clear();
        std::fill(trail.begin(), trail.end(), 0.0f);
        wetPixels.clear();
        trailLeft = false;
        renderedEmpty = false;
        for (int strip = 0; strip < 4; ++strip) {
            auto& pixels = owner.strips_[static_cast<std::size_t>(first + strip)];
            std::fill(pixels.begin(), pixels.end(), 0);
            owner.changed_[static_cast<std::size_t>(first + strip)] = true;
        }
        std::fill(alpha.begin(), alpha.end(), 0.0f);
        drawn.clear();
    }

    bool idle() const noexcept {
        return drops.empty() && trickles.empty() && !trailLeft;
    }

    float ownerCatchUp{1.0f};
};

RainSurface::~RainSurface() = default;

RainSurface::RainSurface(int pixels, bool flat)
    : detail_(RainDetail::of(pixels)), flat_(flat) {
    for (auto& strip : strips_) strip.assign(static_cast<std::size_t>(detail_.width * detail_.width * 4U * 4U), 0);
    for (int i = 0; i < PanelCount; ++i) panels_[static_cast<std::size_t>(i)] = std::make_unique<Panel>(*this, i);
}

bool RainSurface::tick(const RainSurfaceConfig& config) {
    changed_.fill(false);
    const int style = static_cast<int>(config.style);
    if (style != style_) {
        clear();
        style_ = style;
    }
    if (config.amount <= 0.0f) {
        if (empty_) return false;
        for (auto& panel : panels_) {
            panel->clear();
            panel->panelChanged = true;
        }
        empty_ = true;
        return true;
    }
    const int usedPanels = std::clamp(config.usedSides / 4, 1, 4);
    float mean = 0.0f;
    if (evening_ > 0) {
        --evening_;
        for (int p = 0; p < usedPanels; ++p) mean += static_cast<float>(panels_[static_cast<std::size_t>(p)]->drops.size());
        mean /= static_cast<float>(usedPanels);
    }
    bool wet = false;
    bool changedAny = false;
    for (int p = 0; p < usedPanels; ++p) {
        Panel& panel = *panels_[static_cast<std::size_t>(p)];
        panel.share = config.sideShare[static_cast<std::size_t>(p)];
        panel.lean = config.sideLean[static_cast<std::size_t>(p)];
        panel.ownerCatchUp = evening_ > 0 && static_cast<float>(panel.drops.size()) < mean * 0.8f ? 6.0f : 1.0f;
        panel.panelChanged = false;
        if (config.style == RainStyle::Streaks) panel.tickStreaks(config.intensity, config.amount);
        else panel.tickDrops(config.intensity, config.amount);
        if (panel.idle()) {
            if (!panel.renderedEmpty) {
                panel.clear();
                panel.renderedEmpty = true;
                panel.panelChanged = true;
            }
        } else {
            panel.renderedEmpty = false;
            panel.panelChanged = true;
            wet = true;
            (void)panel.render(config.style);
        }
        for (int s = 0; s < 4; ++s) {
            changedAny = changedAny || changed_[static_cast<std::size_t>(p * 4 + s)];
        }
    }
    empty_ = !wet;
    return changedAny;
}

void RainSurface::clear() noexcept {
    for (auto& panel : panels_) if (panel) panel->clear();
    empty_ = true;
    for (auto& changed : changed_) changed = true;
}

std::size_t RainSurface::count() const noexcept {
    std::size_t n = 0;
    for (const auto& panel : panels_) n += panel->drops.size() + panel->trickles.size();
    return n;
}

std::size_t RainSurface::runningCount() const noexcept {
    std::size_t n = 0;
    for (const auto& panel : panels_) {
        for (const auto& drop : panel->drops) if (drop.running) ++n;
    }
    return n;
}

std::size_t RainSurface::count(int side) const noexcept {
    if (side < 0 || side >= PanelCount) return 0;
    const auto& panel = panels_[static_cast<std::size_t>(side)];
    return panel->drops.size() + panel->trickles.size();
}

bool RainSurface::changed(int strip) const noexcept {
    return strip >= 0 && strip < StripCount && changed_[static_cast<std::size_t>(strip)];
}

const std::vector<std::uint8_t>& RainSurface::pixels(int strip) const noexcept {
    static const std::vector<std::uint8_t> empty;
    if (strip < 0 || strip >= StripCount) return empty;
    return strips_[static_cast<std::size_t>(strip)];
}

} // namespace weather_glass::sim
