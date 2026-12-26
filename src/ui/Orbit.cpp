#include "Hud.h"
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

// Two diffuse colour pools keep the outer stage dark and the centre clear.
// No particles, noise textures or per-pixel trigonometry in the backdrop.
void Renderer::background(Graphics& g, Box b, int palette, float opacity) {
    const int w = std::clamp(roundToInt(b.getWidth()), 8, 1800);
    const int h = std::clamp(roundToInt(b.getHeight()), 8, 1080);
    if (sky.getWidth() != w || sky.getHeight() != h || skyPalette != palette) {
        skyPalette = palette;
        sky = Image(Image::RGB, w, h, false, SoftwareImageType{});
        Graphics canvas(sky);
        const float span = float(std::min(w, h));
        const auto& stops = ramp(palette);
        canvas.fillAll(Colour(0xff040711));
        for (int i : {0, 2}) {
            auto tone = Colour(stops[i] | 0xff000000u);
            Point<float> origin(w * .5f + (i - 1) * .29f * span, h * .5f + (i - 1) * .095f * span);
            ColourGradient pool(tone.withAlpha(.132f), origin, tone.withAlpha(0.f),
                                origin.translated(.55f * span, 0), true);
            pool.addColour(.38, tone.withAlpha(.059f));
            pool.addColour(.65, tone.withAlpha(.016f));
            canvas.setGradientFill(pool);
            canvas.fillAll();
        }
    }
    g.setOpacity(opacity);
    g.drawImage(sky, b);
    g.setOpacity(1.f);
}

void Renderer::prepare(const Settings& s) {
    motion.render(rays, s);
    // Continuous palettes. Keep the most saturated colours in the translucent fabric.
    const auto& stops = ramp(s.colour);
    std::array<Colour3, 4> c;
    for (int i = 0; i < 4; ++i) {
        const Colour stop(stops[i] | 0xff000000u);
        c[i] = {stop.getFloatRed(), stop.getFloatGreen(), stop.getFloatBlue()};
    }
    const float t = s.reducedMotion ? 0.f : float(std::fmod(motion.travel, 100. * turn));
    for (int i = 0; i < sectors; ++i) {
        const float a = turn * i / sectors;
        const float f = unit(.49f + .48f * std::cos(a - .32f + .12f * std::sin(t * .38f)) +
                             .067f * std::sin(a * 3 - .66f * t) + .23f * rays[i].fringe) *
                        3;
        const int j = std::min(int(f), 2);
        const auto u = c[j], v = c[j + 1];
        hues[i] = {std::lerp(u.r, v.r, f - j), std::lerp(u.g, v.g, f - j), std::lerp(u.b, v.b, f - j)};
    }
    // The normal depends on the angular interval, independent of distance from the centre.
    for (int i = 0; i < sectors; ++i) {
        const float r = rays[i].radius, next = rays[(i + 1) % sectors].radius;
        normals[i] = 1.f / std::sqrt(1.f + sq((next - r) * sectors / turn / std::max(.3f, r)));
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
    const float strands = std::clamp(n * .022f, 3.f, 14.f);
    const float invPixel = 1.f / pixel;
    const float invMesh = invPixel / strands;
    Image::BitmapData img(colourImage, Image::BitmapData::writeOnly);
    for (int y = 0; y < n; ++y) {
        auto row = reinterpret_cast<PixelARGB*>(img.getLinePointer(y));
        for (int x = 0; x < n; ++x) {
            const auto [rho, k] = polar[y * n + x];
            if (rho > 1.f || rho < .14f) {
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
            const float core = unit(1.24f - dist * invPixel);
            const float halo =
                glow * (1.08f * bell(dist * 110.f) + .39f * bell(dist * 27.f) + .10f * bell(d * 7.f));
            auto fabric = [&](float width, float count, float factor) {
                if (d * width <= 0 || std::abs(d) >= std::abs(width))
                    return 0.f;
                const float v = d / width;
                const float z = fract((v + .18f * v * (1 - v)) * count);
                const float mesh = unit(1.f - std::abs(z - .5f) * 5.3f) * unit(std::abs(width) * factor - .3f);
                return std::min(1.f, v * (1.f - v) * 12.f) * (.055f + .23f * sq(1 - v) + .48f * mesh) +
                       .72f * bell((v - .965f) * 43);
            };
            const float veil = silk <= 0 ? 0.f
                                         : silk * (fabric(fold, strands, invMesh) +
                                                   .78f * fabric(fringe, strands * .72f, invMesh / .72f));
            const float fade = unit((1 - rho) * 10) * unit((rho - .14f) * 7);
            const float intensity = fade * (.17f + .83f * active) * (.57f + .65f * heat);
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
    return min(1.0,v*(1.0-v)*12.0)*(.055+.23*(1.0-v)*(1.0-v)+.48*mesh)+.72*bell((v-.965)*43.0);
}
void main(){
    vec2 pos=(pixelPos + screenBounds.xy - region.xy)/region.zw*2.0-1.0;
    float rho=length(pos);
    if(rho>1.0 || rho<.14){gl_FragColor=vec4(0.0);return;}
    float angle=atan(pos.y,pos.x)/6.28318530718+.5/512.0;
    vec4 ray=texture2D(orbitData,vec2(angle,.25));
    vec4 tint=texture2D(orbitData,vec2(angle,.75));
    vec3 hue=tint.rgb;
    float d=rho-ray.x;
    float dist=abs(d)*tint.a;
    float pix=max(2.0/region.z,.0023);
    float n=clamp(region.z*.022,3.0,14.0);
    float core=unit1(1.24-dist/pix);
    float halo=glow*(1.08*bell(dist*110.0)+.39*bell(dist*27.0)+.10*bell(d*7.0));
    float veil=silk*(fabric(d,ray.y,n,pix)+.78*fabric(d,ray.z,n*.72,pix));
    float intensity=unit1((1.0-rho)*10.0)*unit1((rho-.14)*7.0)*(.17+.83*activeLevel)*(.57+.65*ray.w);
    float colour=intensity*(1.6*core+halo+veil);
    float white=intensity*(.85*core+.16*glow*bell(dist/.006)+.08*veil);
    gl_FragColor=clamp(vec4(hue*colour+white,colour+white),0.0,1.0)*pixelAlpha*fadeAlpha;
}
)glsl";
struct Texture final : ReferenceCountedObject {
    OpenGLGraphicsContextCustomShader program{fragment};
    GLuint id = 0;
    bool valid = false;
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
    constexpr auto key = "SPECTRA.Orbit.3";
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
        data[i + sectors] = {c.r, c.g, c.b, normals[i]};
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
        GLint w = 0;
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &w);
        handle->valid = w == sectors;
    } else
        glBindTexture(GL_TEXTURE_2D, handle->id);
    if (handle->valid)
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, sectors, 2, GL_RGBA, GL_FLOAT, data.data());
    ctx->extensions.glActiveTexture(GLenum(previous));
    if (handle->valid) {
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
    return handle->valid;
}
void Renderer::dust(Graphics& g, Box b, const Settings& s, bool coarse) {
    if (s.reducedMotion || motion.drive < .01f || s.sparks <= 0 || b.getWidth() < 140)
        return;
    const float r = b.getWidth() * .5f;
    const int count = std::min(coarse ? 72 : 340, int(r * .94f));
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
        auto& batch = batches[4 * hue + bucket];
        if (size < 1.6f)
            batch.addRectangle(pt.x - size * .44f, pt.y - size * .44f, size * .88f, size * .88f);
        else
            batch.addEllipse(pt.x - size * .5f, pt.y - size * .5f, size, size);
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
    const float scale = d * .0044f;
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
        g.setFont(hudFont(std::clamp(d * .027f, 9.f, 31.f), true).withExtraKerningFactor(.18f));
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
        background(g, area, s.colour, opacity);
    const auto d = std::min(area.getWidth(), area.getHeight());
    const auto box = area.withSizeKeepingCentre(d, d);
    const float luminous = std::sqrt(unit(glow)) * 1.22f;
    const float silk = s.silk * unit(d / 145.f);
    shader = gpu(g, owner, box, luminous, silk, coarse, opacity);
    if (!shader)
        cpu(g, box, luminous, silk, coarse, opacity);
    if (stage || d > 210)
        dust(g, box, s, coarse);
    if (s.signature)
        signature(g, box);
}
} // namespace spectra::orbit
