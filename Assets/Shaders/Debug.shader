#ifdef VERTEX

LAYOUT_IN(0, vec3 aPosition);
LAYOUT_IN(1, vec4 aColor);

uniform mat4 uViewProjection;

VS_OUT(vec4 oColor);

vec4 vs_main()
{
    oColor = aColor;
    return uViewProjection * vec4(aPosition, 1.0);
}

VS_MAIN(vs_main);
#endif

#ifdef PIXEL
LAYOUT_OUT(0, vec4 fragColor);

PS_IN(vec4 oColor);

vec4 ps_main()
{
    return oColor;
}

PS_MAIN(ps_main, fragColor);
#endif