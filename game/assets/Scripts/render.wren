import "math" for Vec4
import "graphics" for RenderPipeline, RenderQueue, Material

// Bits of MeshRenderer.layers that ForwardPipeline knows about.
class Layers {
    static default { 1 }
    static outline { 2 }                                // drawn with an outline, through walls
    static all { 0xFFFFFFFF }
}

// The game's render pipeline (see "Render Pipeline" in the game settings): lit geometry, sky
// and effects into an HDR texture, then bloom, the outline mask, and one composite pass that
// tonemaps into the camera's target.
class ForwardPipeline is RenderPipeline {
    construct new() {
        _bright = Material.new("[assets]/Shaders/Post/BloomBright.shader")
        _blur = Material.new("[assets]/Shaders/Post/BloomBlur.shader")
        _composite = Material.new("[assets]/Shaders/Post/Composite.shader")
        _outlineMask = Material.new("[assets]/Shaders/Post/OutlineMask.shader")
    }

    render(context, camera) {
        var hdr = context.temporary(1, true)

        context.drawShadows()
        context.setTarget(hdr)
        context.clearBackground()
        context.setupCamera()
        context.drawRenderers(RenderQueue.geometry, Layers.all, null)
        context.drawSky()
        context.drawRenderers(RenderQueue.translucent, Layers.all, null)
        context.drawParticles()
        context.drawGizmos()

        var mask = drawOutlineMask(context)
        var bloom = drawBloom(context, hdr)

        context.setGlobalTexture("Bloom", bloom)
        context.setGlobalTexture("OutlineMask", mask)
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
