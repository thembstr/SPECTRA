#include "Orbit.h"
namespace spectra::orbit {
using namespace juce;
namespace {
float seed(uint32_t n) {
    n ^= n >> 16;
    n *= 0x7feb352du;
    n ^= n >> 15;
    n *= 0x846ca68bu;
    n ^= n >> 16;
    return float(n & 0x00ffffffu) / 16777216.f;
}
float noise(float x, float y) {
    const int i = int(std::floor(x)), j = int(std::floor(y));
    const uint32_t k = uint32_t(i) + uint32_t(j) * 4093u;
    x -= i;
    y -= j;
    x = x * x * (3 - 2 * x);
    y = y * y * (3 - 2 * y);
    return std::lerp(std::lerp(seed(k), seed(k + 1), x), std::lerp(seed(k + 4093), seed(k + 4094), x), y);
}
uint8 byte(float x) {
    return uint8(unit(x) * 255.f + .5f);
}
float sq(float x) {
    return x * x;
}
float bell(float x) {
    return 1.f / (1.f + x * x);
}
float fract(float x) {
    return x - std::floor(x);
}
} // namespace

// A static star field sits behind the moving material. Cache at logical resolution.
void Renderer::background(Graphics& g, Box b, bool stage, float opacity) {
    const int w = std::clamp(int(b.getWidth()), 8, 1800), h = std::clamp(int(b.getHeight()), 8, 1080);
    if (sky.getWidth() != w || sky.getHeight() != h) {
        sky = Image(Image::RGB, w, h, false, SoftwareImageType{});
        Image::BitmapData map(sky, Image::BitmapData::writeOnly);
        float span = 2.f / std::min(w, h);
        for (int j = 0; j < h; ++j) {
            auto* row = reinterpret_cast<PixelRGB*>(map.getLinePointer(j));
            for (int i = 0; i < w; ++i) {
                const float x = (i - .5f * w) * span, y = (j - .5f * h) * span;
                const float grain = seed(j * w + i);
                const float radius = std::sqrt(x * x + y * y);
                const float u = 2.3f * x - 1.8f * y + 23, v = y * 4.1f + x * 1.7f + 45;
                const float gas = noise(u, v) * .53f + noise(u * 2.5f, v * 2.4f) * .28f +
                                  noise(u * 6, v * 6) * .13f + noise(u * 17, v * 17) * .06f;
                const float mist = unit((gas - .18f) * 1.7f) *
                                   (.14f + .86f * bell((y + x * .33f + .08f) * 2.5f)) *
                                   unit((radius - .26f) * 2.3f);
                const float left = bell(x + 1.06f), right = bell(x - 1.06f);
                const float spot =
                    grain > .9986f ? sq((grain - .9986f) / .0014f) * .53f * unit((radius - .3f) * 2) : 0.f;
                const float base = .011f + .008f * seed(j * w + i + 97022u);
                row[i].setARGB(255, byte(base + mist * (.022f + .098f * right) + spot * .72f),
                               byte(base + .006f + mist * (.031f + .067f * left) + spot * .88f),
                               byte(base + .035f + mist * (.10f + .08f * right + .052f * left) + spot));
            }
        }
    }
    g.setOpacity(opacity);
    g.drawImage(sky, b);
    g.setOpacity(1.f);
    (void)stage;
}

void Renderer::prepare(const Settings& s) {
    motion.render(rays, s);
    // Continuous palettes. Keep the most saturated colours in the translucent fabric.
    constexpr Colour3 swatches[][4] = {
        {{.005f, .95f, .94f}, {.04f, .38f, 1.f}, {.48f, .11f, 1.f}, {1.f, .13f, .65f}},
        {{.02f, 1.f, .44f}, {.02f, .99f, .86f}, {.01f, .61f, 1.f}, {.22f, .24f, 1.f}},
        {{1.f, .18f, .33f}, {1.f, .41f, .06f}, {1.f, .68f, .04f}, {1.f, .92f, .38f}},
        {{.79f, .82f, .93f}, {.99f, 1.f, 1.f}, {.65f, .79f, .96f}, {.8f, .92f, 1.f}},
        {{.94f, .99f, .07f}, {.41f, 1.f, .05f}, {.12f, .94f, .32f}, {.015f, .98f, .79f}}};
    auto c = swatches[std::clamp(s.colour, 0, 4)];
    const float t = float(std::fmod(motion.travel, 100. * turn));
    for (int i = 0; i < sectors; ++i) {
        const float a = turn * i / sectors;
        const float f = unit(.44f + .47f * std::cos(a + .38f + .18f * std::sin(t * .38f)) +
                             .12f * std::sin(a * 3 - .66f * t) + .26f * rays[i].fringe) *
                        3;
        const int j = std::min(int(f), 2);
        const auto u = c[j], v = c[j + 1];
        hues[i] = {std::lerp(u.r, v.r, f - j), std::lerp(u.g, v.g, f - j), std::lerp(u.b, v.b, f - j)};
    }
}

// The same shading model is evaluated on CPU when the host cannot supply a GL context.
void Renderer::cpu(Graphics& g, Box b, float glow, float silk, bool coarse, float opacity) {
    const int n = std::clamp(roundToInt(b.getWidth() * (coarse ? .8f : 1.f)), 20, coarse ? 512 : 1200);
    if (colourImage.getWidth() != n) {
        polar.resize(n * n);
        colourImage = Image(Image::ARGB, n, n, true, SoftwareImageType{});
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const float u = (x + .5f) * 2 / n - 1.f, v = (y + .5f) * 2 / n - 1.f;
                polar[y * n + x] = {std::sqrt(u * u + v * v), fract(std::atan2(v, u) / turn) * sectors};
            }
    }
    const float pixel = std::max(2.f / n, .0023f), active = motion.drive;
    const float strands = std::clamp(n * .038f, 4.f, 24.f);
    // The normal depends on the angular interval, independent of distance from the centre.
    std::array<float, sectors> normals;
    for (int i = 0; i < sectors; ++i) {
        const float r = rays[i].radius, next = rays[(i + 1) % sectors].radius;
        normals[i] = 1.f / std::sqrt(1.f + sq((next - r) * sectors / turn / std::max(.3f, r)));
    }
    Image::BitmapData img(colourImage, Image::BitmapData::writeOnly);
    for (int y = 0; y < n; ++y) {
        auto row = reinterpret_cast<PixelARGB*>(img.getLinePointer(y));
        for (int x = 0; x < n; ++x) {
            const auto [rho, k] = polar[y * n + x];
            if (rho > 1.f || rho < .10f) {
                row[x].setARGB(0, 0, 0, 0);
                continue;
            }
            const int i = int(k) & (sectors - 1), j = (i + 1) & (sectors - 1);
            const float t = k - int(k);
            const Ray a = rays[i], b1 = rays[j];
            auto blend = [t](float start, float end) { return start + (end - start) * t; };
            const float d = rho - blend(a.radius, b1.radius);
            const float heat = blend(a.heat, b1.heat);
            const float fold = blend(a.fold, b1.fold);
            const float fringe = blend(a.fringe, b1.fringe);
            const float dist = std::abs(d) * normals[i];
            const float core = unit(1.24f - dist / pixel);
            const float halo =
                glow * (1.14f * bell(dist / .010f) + .46f * bell(dist / .046f) + .17f * bell(d / .165f));
            auto fabric = [&](float width, float count) {
                if (d * width <= 0 || std::abs(d) >= std::abs(width))
                    return 0.f;
                const float v = d / width;
                const float z = fract((v + .18f * v * (1 - v)) * count);
                const float mesh =
                    unit(1.f - std::abs(z - .5f) * 5.3f) * unit(std::abs(width) / (pixel * count) - .3f);
                return std::min(1.f, v * (1.f - v) * 12.f) * (.15f + .35f * sq(1 - v) + .44f * mesh) +
                       .5f * bell((v - .94f) * 23);
            };
            const float veil = silk * (fabric(fold, strands) + .78f * fabric(fringe, strands * .72f));
            const float fade = unit((1 - rho) * 10) * unit((rho - .14f) * 7);
            const float intensity = fade * (.12f + .88f * active) * (.57f + .65f * heat);
            const float colour = intensity * (1.6f * core + halo + veil);
            const float white = intensity * (.85f * core + .16f * glow * bell(dist / .006f) + .08f * veil);
            const auto c = hues[i], cc = hues[j];
            const float alpha = unit(white + colour);
            row[x].setARGB(byte(alpha), byte(blend(c.r, cc.r) * colour + white),
                           byte(blend(c.g, cc.g) * colour + white), byte(blend(c.b, cc.b) * colour + white));
        }
    }
    g.setOpacity(opacity);
    g.drawImage(colourImage, b);
    g.setOpacity(1.f);
}

namespace {
using namespace juce::gl;
constexpr auto fragment = R"glsl(
uniform sampler2D orbitData;
uniform vec4 region, screenBounds;
uniform float activeLevel, glow, silk, fadeAlpha;
float bell(float x) {return 1.0/(1.0+x*x);}
float unit1(float x){return clamp(x,0.0,1.0);}
float fabric(float d,float w,float n,float pix){
    if(d*w<=0.0 || abs(d)>=abs(w)) return 0.0;
    float v=d/w;
    float z=fract((v+.18*v*(1.0-v))*n);
    float mesh=unit1(1.0-abs(z-.5)*5.3)*unit1(abs(w)/(pix*n)-.3);
    return min(1.0,v*(1.0-v)*12.0)*(.15+.35*(1.0-v)*(1.0-v)+.44*mesh)+.5*bell((v-.94)*23.0);
}
void main(){
    vec2 pos=(pixelPos + screenBounds.xy - region.xy)/region.zw*2.0-1.0;
    float rho=length(pos);
    if(rho>1.0 || rho<.10){gl_FragColor=vec4(0.0);return;}
    float angle=atan(pos.y,pos.x)/6.28318530718+.5/512.0;
    vec4 ray=texture2D(orbitData,vec2(angle,.25));
    vec3 hue=texture2D(orbitData,vec2(angle,.75)).rgb;
    float dr=texture2D(orbitData,vec2(angle+.5/512.0,.25)).r-texture2D(orbitData,vec2(angle-.5/512.0,.25)).r;
    float d=rho-ray.x;
    float slope=dr*81.48733/max(.3,ray.x);
    float dist=abs(d)*inversesqrt(1.0+slope*slope);
    float pix=max(2.0/region.z,.0023);
    float n=clamp(region.z*.038,4.0,24.0);
    float core=unit1(1.24-dist/pix);
    float halo=glow*(1.14*bell(dist/.010)+.46*bell(dist/.046)+.17*bell(d/.165));
    float veil=silk*(fabric(d,ray.y,n,pix)+.78*fabric(d,ray.z,n*.72,pix));
    float intensity=unit1((1.0-rho)*10.0)*unit1((rho-.14)*7.0)*(.12+.88*activeLevel)*(.57+.65*ray.w);
    float colour=intensity*(1.6*core+halo+veil);
    float white=intensity*(.85*core+.16*glow*bell(dist/.006)+.08*veil);
    gl_FragColor=clamp(vec4(hue*colour+white,colour+white),0.0,1.0)*pixelAlpha*fadeAlpha;
}
)glsl";
struct Texture final : ReferenceCountedObject {
    OpenGLGraphicsContextCustomShader program{fragment};
    GLuint id = 0;
    ~Texture() override {
        if (id)
            glDeleteTextures(1, &id);
    }
};
} // namespace
bool Renderer::gpu(Graphics& g, Component& owner, Box plot, float glow, float silk, bool coarse,
                   float opacity) {
    using namespace juce::gl;
    auto* ctx = OpenGLContext::getCurrentContext();
    if (!ctx || !ctx->getTargetComponent())
        return false;
    constexpr auto key = "SPECTRA.Orbit.1";
    auto* handle = static_cast<Texture*>(ctx->getAssociatedObject(key));
    if (!handle) {
        handle = new Texture();
        ctx->setAssociatedObject(key, handle);
    }
    auto& gc = g.getInternalContext();
    if (!handle->program.getProgram(gc))
        return false;
    const auto dest = ctx->getTargetComponent()->getLocalArea(&owner, plot) * float(ctx->getRenderingScale());
    std::array<Ray, sectors * 2> data;
    static_assert(sizeof(Ray) == sizeof(float) * 4);
    for (int i = 0; i < sectors; ++i) {
        data[i] = rays[i];
        auto c = hues[i];
        data[i + sectors] = {c.r, c.g, c.b, 1};
    }
    GLint previous = GL_TEXTURE0, binding = 0;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &previous);
    ctx->extensions.glActiveTexture(GL_TEXTURE2);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &binding);
    if (!handle->id) {
        glGenTextures(1, &handle->id);
        glBindTexture(GL_TEXTURE_2D, handle->id);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, sectors, 2, 0, GL_RGBA, GL_FLOAT, nullptr);
    } else
        glBindTexture(GL_TEXTURE_2D, handle->id);
    GLint w = 0;
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &w);
    if (w == sectors)
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, sectors, 2, GL_RGBA, GL_FLOAT, data.data());
    ctx->extensions.glActiveTexture(GLenum(previous));
    if (w == sectors) {
        handle->program.onShaderActivated = [&](OpenGLShaderProgram& s) {
            s.setUniform("orbitData", 2);
            s.setUniform("region", dest.getX(), dest.getY(), dest.getWidth(), dest.getHeight());
            s.setUniform("activeLevel", motion.drive);
            s.setUniform("glow", glow);
            s.setUniform("silk", silk * (coarse ? .75f : 1.f));
            s.setUniform("fadeAlpha", opacity);
        };
        g.setColour(Colours::white);
        handle->program.fillRect(gc, plot.toNearestInt());
        handle->program.onShaderActivated = {};
    }
    ctx->extensions.glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, GLuint(binding));
    ctx->extensions.glActiveTexture(GLenum(previous));
    return w == sectors;
}
void Renderer::dust(Graphics& g, Box b, const Settings& s, bool coarse) {
    if (motion.drive < .01f || s.sparks <= 0 || b.getWidth() < 100)
        return;
    const float r = b.getWidth() * .5f;
    const int count = std::min(coarse ? 240 : 950, int(r * 2.45f));
    const double time = motion.travel;
    std::array<Path, 20> batches;
    for (int i = 0; i < count; ++i) {
        const float id = float(i);
        const float age = float(std::fmod(seed(i + 327) + time * (.12f + .39f * seed(i + 194)), 1.));
        const float a = turn * seed(i + 732) + .11f * std::sin(time * .71f + id) + age * .16f;
        const int j = int(fract(a / turn) * sectors) & (sectors - 1);
        const auto ray = rays[j];
        const float power =
            unit(ray.heat * (.29f + motion.top * .34f + motion.hit * .49f) + .16f * motion.drive);
        const float radius =
            ray.radius + (.01f + age * age * (.095f + .79f * seed(i + 584))) * ((i % 5) ? 1.f : -.78f);
        const float light =
            power * unit((1 - age) * 1.65f) * (.28f + seed(i + 982) * .72f) * unit((radius - .22f) * 6);
        if (light < .045f)
            continue;
        const float size = (.63f + light * 1.46f) * std::clamp(r / 218.f, .65f, 1.4f);
        const auto pt = b.getCentre() + Point<float>(std::cos(a), std::sin(a)) * (radius * r);
        const int bucket = std::min(3, int(4 * light));
        const int hue = std::min(4, int(2.5f * (1 + std::cos(a))));
        batches[4 * hue + bucket].addEllipse(pt.x - size * .5f, pt.y - size * .5f, size, size);
    }
    for (int j = 0; j < 20; ++j) {
        const auto hue = hues[int(std::acos(-.8f + .4f * (j / 4)) / turn * sectors)];
        const auto c = Colour::fromFloatRGBA(hue.r, hue.g, hue.b, 1)
                           .interpolatedWith(Colours::white, .23f + .12f * (j % 4));
        g.setColour(c.withAlpha(s.sparks * motion.drive * (.23f + .24f * (j % 4))));
        g.fillPath(batches[j]);
    }
}

void Renderer::signature(Graphics& g, Box box) {
    // A compact custom mark. Keep the centre open in small instrument tiles.
    const float d = box.getWidth();
    if (d < 140)
        return;
    const auto ctr = box.getCentre();
    const bool name = d >= 310;
    const float scale = d * .0053f;
    const float y = ctr.y - (name ? scale * 3.1f : 0.f);
    Path mark;
    const float lengths[]{.47f, .82f, 1.f, .70f, .37f};
    for (int i = 0; i < 5; ++i) {
        float h = scale * lengths[i] * 6.5f;
        float x = ctr.x + (i - 2) * scale * 3.15f;
        float offset = h * .345f, weight = scale * 1.04f;
        mark.startNewSubPath(x - offset - weight, y + h);
        mark.lineTo(x + offset - weight, y - h + weight * .81f);
        mark.lineTo(x + offset + weight, y - h);
        mark.lineTo(x - offset + weight, y + h - weight * .81f);
        mark.closeSubPath();
    }
    g.setColour(Colour(0xfff2f6ff).withAlpha(.65f + .30f * motion.drive));
    g.fillPath(mark);
    if (name) {
        g.setFont(Font(std::clamp(d * .0245f, 8.75f, 28.f), Font::bold).withExtraKerningFactor(.255f));
        g.setColour(Colour(0xffe9f2ff).withAlpha(.69f + .23f * motion.drive));
        g.drawText("SPECTRA", Box(ctr.x - d * .122f, ctr.y + d * .041f, d * .25f, d * .044f),
                   Justification::centred, false);
    }
}
void Renderer::draw(Graphics& g, Component& owner, Box area, const Frame& frame, const Settings& s, float glow,
                    bool coarse, bool stage, float opacity) {
    if (area.getWidth() < 4 || area.getHeight() < 4)
        return;
    Graphics::ScopedSaveState saved(g);
    g.reduceClipRegion(area.toNearestInt());
    motion.push(frame, s.sensitivity);
    prepare(s);
    if (s.black) {
        g.setColour(Colours::black.withAlpha(opacity));
        g.fillRect(area);
    } else
        background(g, area, stage, opacity);
    const auto d = std::min(area.getWidth(), area.getHeight());
    const auto box = area.withSizeKeepingCentre(d, d);
    const float luminous = std::sqrt(unit(glow)) * 1.22f;
    const float silk = s.silk * unit(d / 145.f);
    shader = gpu(g, owner, box, luminous, silk, coarse, opacity);
    if (!shader)
        cpu(g, box, luminous, silk, coarse, opacity);
    dust(g, box, s, coarse);
    if (s.signature)
        signature(g, box);
}
} // namespace spectra::orbit
