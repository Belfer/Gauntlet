#include "gauntlet/framework/systems/ui.hpp"
#include <gauntlet/engine/core/profiler.hpp>

#include <gauntlet/engine/core/data.hpp>
#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/core/macros.hpp>
#include <gauntlet/engine/containers/list.hpp>
#include <gauntlet/engine/modules/graphics.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>

#include <ui_default_font.h>

#define STB_RECT_PACK_IMPLEMENTATION
#include <stb_rect_pack.h>
#define STB_TRUETYPE_IMPLEMENTATION
#include <stb_truetype.h>

static constexpr i32 ATLAS_SIZE = 1024;
// With icon fonts registered the atlas grows to make room for them.
static constexpr i32 ATLAS_SIZE_ICONS = 2048;
// Icons are baked once at this height and scaled when drawn.
static constexpr f32 ICON_BAKE_SIZE = 64.0f;
static constexpr i32 FIRST_CHAR = 32;
static constexpr i32 NUM_CHARS = 95;

// Two baked sizes: small text uses the small one so it stays sharp when minified.
static constexpr f32 BAKE_SIZES[2] = { 24.0f, 64.0f };

static const char* UI_VERTEX_SRC = R"(
layout (location = 0) in vec2 Position;
layout (location = 1) in vec2 UV;
layout (location = 2) in vec4 Color;

layout (std140) uniform UIBuffer
{
    vec4 CanvasSize; // xy: canvas size in UI units
};

out vec2 Frag_UV;
out vec4 Frag_Color;

void main()
{
    vec2 ndc = Position / CanvasSize.xy * 2.0 - 1.0;
    gl_Position = vec4(ndc.x, -ndc.y, 0.0, 1.0);
    Frag_UV = UV;
    Frag_Color = Color;
}
)";

static const char* UI_PIXEL_SRC = R"(
in vec2 Frag_UV;
in vec4 Frag_Color;

uniform sampler2D FontAtlas;

layout (location = 0) out vec4 Out_Color;

void main()
{
    Out_Color = vec4(Frag_Color.rgb, Frag_Color.a * texture(FontAtlas, Frag_UV).a);
}
)";

struct UIVertex
{
    f32 x, y;
    f32 u, v;
    Vec4 color;
};

struct IconFontData
{
    String path;
    List<u8> ttf;
    List<i32> codepoints;
    List<stbtt_packedchar> chars; // one per codepoint
};

struct UIState
{
    stbtt_packedchar chars[2][NUM_CHARS];
    bool fontLoaded = false;
    i32 atlasSize = ATLAS_SIZE;

    GraphicsHandle atlas = INVALID_GRAPHICS_HANDLE;
    GraphicsHandle shaders[2] = { INVALID_GRAPHICS_HANDLE, INVALID_GRAPHICS_HANDLE };
    GraphicsHandle pipeline = INVALID_GRAPHICS_HANDLE;
    GraphicsHandle uniforms = INVALID_GRAPHICS_HANDLE;
    GraphicsHandle vertices = INVALID_GRAPHICS_HANDLE;
    GraphicsHandle resources = INVALID_GRAPHICS_HANDLE;

    List<UIVertex> batch;

    Vec2 whiteUV = Vec2(0, 0); // centre of a solid white block in the atlas, for rectangles

    Mat4 viewProj = Mat4::Identity();
    f32 aspect = 16.0f / 9.0f;
};

static UIState* g_ui = nullptr;
// Registered icon fonts: kept outside the UI state so a game can register them before the
// renderer starts the UI (its init runs first); they are baked when it does.
static List<IconFontData> s_iconFonts;

static void PushQuad(f32 x0, f32 y0, f32 x1, f32 y1, f32 u0, f32 v0, f32 u1, f32 v1, const Vec4& color)
{
    auto& b = g_ui->batch;
    b.push_back({ x0, y0, u0, v0, color });
    b.push_back({ x1, y0, u1, v0, color });
    b.push_back({ x1, y1, u1, v1, color });
    b.push_back({ x0, y0, u0, v0, color });
    b.push_back({ x1, y1, u1, v1, color });
    b.push_back({ x0, y1, u0, v1, color });
}

static i32 PickBakeSize(f32 size)
{
    return size <= 30.0f ? 0 : 1;
}

static bool ReadFile(const String& path, List<u8>& out)
{
    InputFile streamFile = File::Open(path);
    std::istream& stream = streamFile.Stream();
    if (stream.fail())
        return false;
    out.assign(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
    return !out.empty();
}

// Packs the text font (and any icon fonts) into an alpha atlas of the given size. False when
// it doesn't fit.
static bool PackAtlas(const List<u8>& ttf, i32 size, List<u8>& alpha)
{
    alpha.assign(static_cast<SizeType>(size) * size, 0);

    stbtt_pack_context pack;
    stbtt_PackBegin(&pack, alpha.data(), size, size, 0, 2, nullptr);
    stbtt_PackSetOversampling(&pack, 2, 2);

    // Reserve a small solid white block so rectangles can share the text pipeline.
    stbrp_rect white = {};
    white.w = 4;
    white.h = 4;
    stbtt_PackFontRangesPackRects(&pack, &white, 1);
    for (i32 y = 0; y < 4; ++y)
        for (i32 x = 0; x < 4; ++x)
            alpha[(white.y + y) * size + white.x + x] = 255;

    bool ok = white.was_packed != 0;
    for (i32 i = 0; i < 2; ++i)
        ok = stbtt_PackFontRange(&pack, ttf.data(), 0, BAKE_SIZES[i], FIRST_CHAR, NUM_CHARS, g_ui->chars[i]) && ok;

    stbtt_PackSetOversampling(&pack, 1, 1);
    for (auto& icons : s_iconFonts)
    {
        icons.chars.assign(icons.codepoints.size(), stbtt_packedchar{});
        stbtt_pack_range range = {};
        range.font_size = ICON_BAKE_SIZE;
        range.array_of_unicode_codepoints = icons.codepoints.data();
        range.num_chars = static_cast<i32>(icons.codepoints.size());
        range.chardata_for_range = icons.chars.data();
        ok = stbtt_PackFontRanges(&pack, icons.ttf.data(), 0, &range, 1) && ok;
    }
    stbtt_PackEnd(&pack);

    g_ui->whiteUV = Vec2((white.x + 2.0f) / size, (white.y + 2.0f) / size);
    return ok;
}

// The project's "UI Font", or the engine's own (Droid Sans Bold, compiled in) when it names
// none or the file can't be read.
static void ReadTextFont(List<u8>& ttf)
{
    const String& path = Data::GetString("UI Font", "", DataTarget::GAME);
    if (!path.empty())
    {
        if (ReadFile(path, ttf))
            return;
        GAUNTLET_LOGE("UI font not found: {} (using the engine's)", path);
    }
    ttf.assign(ui_default_font_data, ui_default_font_data + ui_default_font_size);
}

static void BakeFont()
{
    List<u8> ttf;
    ReadTextFont(ttf);

    List<u8> alpha;
    g_ui->atlasSize = s_iconFonts.empty() ? ATLAS_SIZE : ATLAS_SIZE_ICONS;
    if (!PackAtlas(ttf, g_ui->atlasSize, alpha))
        GAUNTLET_LOGW("UI atlas is full: some glyphs or icons are missing");
    const i32 size = g_ui->atlasSize;

    List<u8> rgba(static_cast<SizeType>(size) * size * 4, 255);
    for (SizeType i = 0; i < alpha.size(); ++i)
        rgba[i * 4 + 3] = alpha[i];

    TextureInfo info;
    info.width = size;
    info.height = size;
    info.format = TextureFormat::RGBA8_UNORM;
    info.flags = TextureFlags::SHADER_RESOURCE | TextureFlags::LINEAR_FILTER;

    BufferData data;
    data.pData = rgba.data();
    data.dataSize = static_cast<u32>(rgba.size());
    if (g_ui->atlas != INVALID_GRAPHICS_HANDLE)
        Graphics::DestroyTexture(g_ui->atlas);
    g_ui->atlas = Graphics::CreateTexture(info, data);
    g_ui->fontLoaded = true;
    if (g_ui->resources != INVALID_GRAPHICS_HANDLE)
        Graphics::BindResource(g_ui->resources, "FontAtlas", g_ui->atlas);
}

void UI::Initialize()
{
    Data::Declare<String>("UI Font", "", DataTarget::GAME, "The TrueType font of the game's UI text (UI.text), e.g. [assets]/Fonts/MyFont.ttf. Empty: the engine's own (Droid Sans Bold).");
    g_ui = new UIState();
    BakeFont();

    ShaderInfo shaderInfo;
    shaderInfo.shaderType = ShaderType::VERTEX;
    shaderInfo.source = UI_VERTEX_SRC;
    g_ui->shaders[0] = Graphics::CreateShader(shaderInfo);
    shaderInfo.shaderType = ShaderType::PIXEL;
    shaderInfo.source = UI_PIXEL_SRC;
    g_ui->shaders[1] = Graphics::CreateShader(shaderInfo);

    LayoutElement layout[] =
    {
        LayoutElement { 0, 0, 2, GraphicsValueType::FLOAT32, false, 0, 0 },
        LayoutElement { 1, 0, 2, GraphicsValueType::FLOAT32, false, 0, 0 },
        LayoutElement { 2, 0, 4, GraphicsValueType::FLOAT32, false, 0, 0 },
    };

    PipelineInfo pipelineInfo;
    pipelineInfo.numRenderTargets = 1;
    pipelineInfo.renderTargetFormats[0] = Graphics::GetColorBufferFormat();
    pipelineInfo.depthStencilFormat = Graphics::GetDepthBufferFormat();
    pipelineInfo.topology = PipelineTopology::TRIANGLES;
    pipelineInfo.faceCull = PipelineFaceCull::NONE;
    pipelineInfo.depthEnable = false;
    pipelineInfo.depthWrite = false;
    pipelineInfo.blendEnable = true;
    pipelineInfo.blend = PipelineBlend::ALPHA;
    pipelineInfo.layoutElements = layout;
    pipelineInfo.numElements = 3;
    pipelineInfo.vertShader = g_ui->shaders[0];
    pipelineInfo.pixelShader = g_ui->shaders[1];
    g_ui->pipeline = Graphics::CreatePipeline(pipelineInfo);

    BufferInfo uniformInfo;
    uniformInfo.type = BufferType::UNIFORM_BUFFER;
    g_ui->uniforms = Graphics::CreateBuffer(uniformInfo);

    BufferInfo vertexInfo;
    vertexInfo.type = BufferType::VERTEX_BUFFER;
    vertexInfo.strideBytes = sizeof(UIVertex);
    g_ui->vertices = Graphics::CreateBuffer(vertexInfo);

    ResourceBindingElement elems[] =
    {
        ResourceBindingElement { ShaderType::VERTEX, "UIBuffer", 1, ResourceBindingType::UNIFORM_BUFFER, ResourceBindingAccess::STATIC },
        ResourceBindingElement { ShaderType::PIXEL, "FontAtlas", 1, ResourceBindingType::TEXTURE, ResourceBindingAccess::STATIC },
    };
    ResourceBindingInfo bindingInfo;
    bindingInfo.resources = elems;
    bindingInfo.numResources = 2;
    g_ui->resources = Graphics::CreateResourceBinding(bindingInfo);
    Graphics::BindResource(g_ui->resources, "UIBuffer", g_ui->uniforms);
    Graphics::BindResource(g_ui->resources, "FontAtlas", g_ui->atlas);
}

void UI::Shutdown()
{
    if (g_ui == nullptr)
        return;

    Graphics::DestroyResourceBinding(g_ui->resources);
    Graphics::DestroyBuffer(g_ui->vertices);
    Graphics::DestroyBuffer(g_ui->uniforms);
    Graphics::DestroyPipeline(g_ui->pipeline);
    Graphics::DestroyShader(g_ui->shaders[0]);
    Graphics::DestroyShader(g_ui->shaders[1]);
    if (g_ui->atlas != INVALID_GRAPHICS_HANDLE)
        Graphics::DestroyTexture(g_ui->atlas);

    delete g_ui;
    g_ui = nullptr;
}

f32 UI::GetWidth()
{
    return CANVAS_HEIGHT * (g_ui ? g_ui->aspect : 16.0f / 9.0f);
}

f32 UI::GetHeight()
{
    return CANVAS_HEIGHT;
}

void UI::Rect(f32 x, f32 y, f32 w, f32 h, const Vec4& color)
{
    if (g_ui == nullptr || color.w <= 0.0f)
        return;

    const Vec2 uv = g_ui->whiteUV;
    PushQuad(x, y, x + w, y + h, uv.x, uv.y, uv.x, uv.y, color);
}

f32 UI::TextWidth(const String& text, f32 size)
{
    if (g_ui == nullptr || !g_ui->fontLoaded)
        return 0.0f;

    const i32 bake = PickBakeSize(size);
    const f32 scale = size / BAKE_SIZES[bake];

    f32 width = 0.0f;
    for (char c : text)
    {
        const i32 index = c - FIRST_CHAR;
        if (index >= 0 && index < NUM_CHARS)
            width += g_ui->chars[bake][index].xadvance * scale;
    }
    return width;
}

static void PushText(const String& text, f32 x, f32 y, f32 size, const Vec4& color)
{
    const i32 bake = PickBakeSize(size);
    const f32 scale = size / BAKE_SIZES[bake];

    // y is the top of the line; stb positions glyphs relative to the baseline.
    f32 penX = x / scale;
    const f32 penY = y / scale + BAKE_SIZES[bake] * 0.8f;

    for (char c : text)
    {
        const i32 index = c - FIRST_CHAR;
        if (index < 0 || index >= NUM_CHARS)
            continue;

        f32 qx = penX, qy = penY;
        stbtt_aligned_quad q;
        stbtt_GetPackedQuad(g_ui->chars[bake], g_ui->atlasSize, g_ui->atlasSize, index, &qx, &qy, &q, 0);
        penX = qx;

        PushQuad(q.x0 * scale, q.y0 * scale, q.x1 * scale, q.y1 * scale, q.s0, q.t0, q.s1, q.t1, color);
    }
}

void UI::Text(const String& text, f32 x, f32 y, f32 size, const Vec4& color, i32 align)
{
    if (g_ui == nullptr || !g_ui->fontLoaded || color.w <= 0.0f)
        return;

    if (align == 1)
        x -= TextWidth(text, size) * 0.5f;
    else if (align == 2)
        x -= TextWidth(text, size);

    const f32 offset = std::max(1.0f, size * 0.06f);
    PushText(text, x + offset, y + offset, size, Vec4(0.0f, 0.0f, 0.0f, color.w * 0.6f));
    PushText(text, x, y, size, color);
}

i32 UI::IconFont(const String& path, const List<i32>& codepoints)
{
    i32 font = -1;
    for (SizeType i = 0; i < s_iconFonts.size(); ++i)
        if (s_iconFonts[i].path == path)
            font = static_cast<i32>(i);

    if (font < 0)
    {
        IconFontData data;
        data.path = path;
        if (!ReadFile(path, data.ttf))
        {
            GAUNTLET_LOGE("Icon font not found: {}", path);
            return -1;
        }
        s_iconFonts.push_back(std::move(data));
        font = static_cast<i32>(s_iconFonts.size() - 1);
    }

    auto& icons = s_iconFonts[font];
    bool added = false;
    for (i32 c : codepoints)
        if (std::find(icons.codepoints.begin(), icons.codepoints.end(), c) == icons.codepoints.end())
        {
            icons.codepoints.push_back(c);
            added = true;
        }
    if (added && g_ui != nullptr)
        BakeFont();
    return font;
}

void UI::Icon(i32 font, i32 codepoint, f32 x, f32 y, f32 size, const Vec4& color)
{
    if (g_ui == nullptr || color.w <= 0.0f || font < 0 || font >= static_cast<i32>(s_iconFonts.size()))
        return;

    const auto& icons = s_iconFonts[font];
    const auto it = std::find(icons.codepoints.begin(), icons.codepoints.end(), codepoint);
    if (it == icons.codepoints.end() || icons.chars.size() != icons.codepoints.size())
        return;

    f32 qx = 0.0f, qy = 0.0f;
    stbtt_aligned_quad q;
    stbtt_GetPackedQuad(icons.chars.data(), g_ui->atlasSize, g_ui->atlasSize, static_cast<i32>(it - icons.codepoints.begin()), &qx, &qy, &q, 0);

    // The glyph's own box, centred on (x, y): ICON_BAKE_SIZE high glyphs are size units high.
    const f32 scale = size / ICON_BAKE_SIZE;
    const f32 w = (q.x1 - q.x0) * scale;
    const f32 h = (q.y1 - q.y0) * scale;
    PushQuad(x - w * 0.5f, y - h * 0.5f, x + w * 0.5f, y + h * 0.5f, q.s0, q.t0, q.s1, q.t1, color);
}

Vec3 UI::WorldToScreen(const Vec3& position)
{
    if (g_ui == nullptr)
        return Vec3(0, 0, -1);

    // Column-major: clip = viewProj * (position, 1).
    const f32* m = g_ui->viewProj.data;
    const f32 cx = m[0] * position.x + m[4] * position.y + m[8] * position.z + m[12];
    const f32 cy = m[1] * position.x + m[5] * position.y + m[9] * position.z + m[13];
    const f32 cw = m[3] * position.x + m[7] * position.y + m[11] * position.z + m[15];
    if (std::abs(cw) < 0.0001f)
        return Vec3(0, 0, -1);

    const f32 nx = cx / cw;
    const f32 ny = cy / cw;
    return Vec3((nx * 0.5f + 0.5f) * GetWidth(), (0.5f - ny * 0.5f) * CANVAS_HEIGHT, cw);
}

void UI::SetCamera(const Mat4& viewProj, f32 viewportWidth, f32 viewportHeight)
{
    if (g_ui == nullptr)
        return;

    g_ui->viewProj = viewProj;
    if (viewportHeight > 0.0f)
        g_ui->aspect = viewportWidth / viewportHeight;
}

void UI::Render()
{
    PROFILE_SCOPE("Game UI", ProfileCategory::UI);
    if (g_ui == nullptr || g_ui->batch.empty() || g_ui->pipeline == INVALID_GRAPHICS_HANDLE)
    {
        Clear();
        return;
    }

    const Vec4 canvas(GetWidth(), CANVAS_HEIGHT, 0.0f, 0.0f);
    Graphics::UpdateBuffer(g_ui->uniforms, BufferData(&canvas, sizeof(Vec4)));
    Graphics::UpdateBuffer(g_ui->vertices, BufferData(g_ui->batch.data(), static_cast<u32>(g_ui->batch.size() * sizeof(UIVertex))));

    Graphics::SetPipeline(g_ui->pipeline);
    Graphics::CommitResources(g_ui->pipeline, g_ui->resources);

    const u64 offset = 0;
    Graphics::SetVertexBuffers(0, 1, &g_ui->vertices, &offset);
    Graphics::Draw(DrawAttribs(static_cast<u32>(g_ui->batch.size())));

    Clear();
}

void UI::Clear()
{
    if (g_ui != nullptr)
        g_ui->batch.clear();
}
