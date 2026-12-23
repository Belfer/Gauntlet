import "math" for Vec4
import "graphics" for RenderPipeline, RenderQueue, Material

// Bits of MeshRenderer.layers that ForwardPipeline knows about.
class Layers {
    static default { 1 }
    static outline { 2 }                                // drawn with an outline, through walls
    static hero { 4 }                                   // the hero and their gear: lights they stand under skip their shadow
    static all { 0xFFFFFFFF }
}

// The game's render pipeline (see "Render Pipeline" in the game settings): lit geometry, sky
// and effects into an HDR texture, then ambient occlusion, bloom, the outline mask, and one
// composite pass that tonemaps into the camera's target.
class ForwardPipeline is RenderPipeline {
    // How dark it is beyond the hero's light (0..1), and where they are on screen: set by the
    // Director each frame (the Deep is dark). The editor's scene view is never darkened.
    static gloom { __gloom == null ? 0 : __gloom }
    static gloom=(v) { __gloom = v }
    static focus { __focus == null ? Vec4.new(0.5, 0.5, 1.78, 0) : __focus }
    static focus=(v) { __focus = v }
    // A colour the whole picture is multiplied by, as much as w (0 none): a blood moon's red.
    static tint { __tint == null ? Vec4.new(1, 1, 1, 0) : __tint }
    static tint=(v) { __tint = v }

    // Quality (the game's Settings menu, settings.wren): the scene renders at this fraction of
    // the screen's resolution and is scaled up (0.5 to 1), and bloom can be turned off.
    static renderScale { __renderScale == null ? 1 : __renderScale }
    static renderScale=(v) { __renderScale = v }
    static bloom { __bloom != false }
    static bloom=(v) { __bloom = v }
    // Screen-space ambient occlusion: shade in corners, under ledges and at the feet of walls.
    static occlusion { __occlusion != false }
    static occlusion=(v) { __occlusion = v }
    // What the screen shows, for tuning: 0 the picture, 1 the ambient occlusion, 2 the
    // occlusion prepass's normals.
    static debugView { __debugView == null ? 0 : __debugView }
    static debugView=(v) { __debugView = v }
    // Torch shadows: how many of the nearest lights cast them (0 to 4; 0 turns them off), the
    // size of each cube face of the shadow map in pixels (128 to 1024), and soft or hard edges.
    static shadowLights { __shadowLights == null ? 4 : __shadowLights }
    static shadowLights=(v) { __shadowLights = v }
    static shadowSize { __shadowSize == null ? 512 : __shadowSize }
    static shadowSize=(v) { __shadowSize = v }
    static shadowSoft { __shadowSoft != false }
    static shadowSoft=(v) { __shadowSoft = v }

    construct new() {
        _bright = Material.new("[assets]/Shaders/Post/BloomBright.shader")
        _blur = Material.new("[assets]/Shaders/Post/BloomBlur.shader")
        _composite = Material.new("[assets]/Shaders/Post/Composite.shader")
        _outlineMask = Material.new("[assets]/Shaders/Post/OutlineMask.shader")
        _aoNormals = Material.new("[assets]/Shaders/Post/AoNormals.shader")
        _ssao = Material.new("[assets]/Shaders/Post/Ssao.shader")
        _aoBlur = Material.new("[assets]/Shaders/Post/AoBlur.shader")
    }

    // Torch shadows. The engine finds the nearest lights and culls what each cube face draws;
    // the pipeline decides how many cast and at what quality. With none, the atlas is still
    // cleared and the lit shaders told so.
    drawShadows(context) {
        context.beginShadows(ForwardPipeline.shadowSize)
        if (ForwardPipeline.shadowLights > 0) {
            var casters = context.shadowCasters(context.viewPosition, ForwardPipeline.shadowLights)
            var slot = 0
            while (slot * 2 < casters.count) {
                context.setShadowCaster(slot, casters[slot * 2], casters[slot * 2 + 1])
                for (face in 0...6) context.drawShadowFace(slot, face)
                slot = slot + 1
            }
        }
        context.endShadows(ForwardPipeline.shadowSoft)
    }

    render(context, camera) {
        var hdr = context.temporary(camera.isSceneView ? 1 : ForwardPipeline.renderScale, true)

        drawShadows(context)
        context.setTarget(hdr)
        context.clearBackground()
        context.setupCamera()
        context.drawRenderers(RenderQueue.geometry, Layers.all, null)
        context.drawSky()
        context.drawRenderers(RenderQueue.translucent, Layers.all, null)
        context.drawParticles()
        context.drawGizmos()

        var occlusion = ForwardPipeline.occlusion ? drawOcclusion(context) : null
        _composite.setFloat("OcclusionStrength", occlusion == null ? 0 : 0.85)

        var mask = drawOutlineMask(context)
        var bloom = ForwardPipeline.bloom ? drawBloom(context, hdr) : mask
        _composite.setFloat("BloomIntensity", ForwardPipeline.bloom ? 0.9 : 0)

        _composite.setFloat("Gloom", camera.isSceneView ? 0 : ForwardPipeline.gloom)
        _composite.setVector("GloomFocus", ForwardPipeline.focus)
        _composite.setVector("Tint", camera.isSceneView ? Vec4.new(1, 1, 1, 0) : ForwardPipeline.tint)
        _composite.setFloat("DebugView", ForwardPipeline.debugView)
        context.setGlobalTexture("Bloom", bloom)
        context.setGlobalTexture("OutlineMask", mask)
        context.setGlobalTexture("Occlusion", occlusion == null ? mask : occlusion)
        context.blit(hdr, null, _composite)
    }

    // White where an outlined renderer is. Clears depth so walls don't hide them; nothing
    // after this needs the scene's depth.
    drawOutlineMask(context) {
        var mask = context.temporary(1, false)
        context.setTarget(mask)
        context.clear(Vec4.new(0, 0, 0, 0), true)
        context.drawRenderers(RenderQueue.all, Layers.outline, _outlineMask)
        return mask
    }

    // Ambient occlusion at half the scene's resolution. The pipeline can't read the scene's
    // depth buffer, so a prepass draws the opaque renderers again with one material that writes
    // view-space normals and depth; the SSAO pass reads that, and a blur that stops at depth
    // edges smooths it. Returns the occlusion texture (white is open).
    drawOcclusion(context) {
        var scale = ForwardPipeline.renderScale * 0.5
        var normals = context.temporary(scale, true)
        context.setTarget(normals)
        context.clear(Vec4.new(0, 0, 0, 0), true)
        context.drawRenderers(RenderQueue.geometry, Layers.all, _aoNormals)

        var raw = context.temporary(scale, false)
        context.blit(normals, raw, _ssao)

        var across = context.temporary(scale, false)
        var done = context.temporary(scale, false)
        context.setGlobalTexture("AoDepth", normals)
        _aoBlur.setVector("Direction", Vec4.new(1, 0, 0, 0))
        context.blit(raw, across, _aoBlur)
        _aoBlur.setVector("Direction", Vec4.new(0, 1, 0, 0))
        context.blit(across, done, _aoBlur)
        return done
    }

    drawBloom(context, source) {
        var half = context.temporary(0.5, true)
        context.blit(source, half, _bright)

        var across = context.temporary(0.25, true)
        var down = context.temporary(0.25, true)
        _blur.setVector("Direction", Vec4.new(1, 0, 0, 0))
        context.blit(half, across, _blur)
        _blur.setVector("Direction", Vec4.new(0, 1, 0, 0))
        context.blit(across, down, _blur)
        return down
    }
}
