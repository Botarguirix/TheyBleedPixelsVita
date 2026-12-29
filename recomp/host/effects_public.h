/* Screen effects without artifacts/private/effects.h, which derives from the game and is never
 * uploaded. Nothing of the game is here: its own shaders arrive at run time, from the player's copy
 * (glShaderSource), and only their syntax is changed, to GLSL 1.10 on the PC and Cg on the Vita.
 * What is written here: the pass-through shaders and the light paper overlay used for the frames
 * without any effect, which is nearly all of them. */
#ifdef __vita__
#define FX_HEAD "#define vec2 float2\n#define vec3 float3\n#define vec4 float4\n#define texture2D tex2D\n#define MIX lerp\n#define atan atan2\n"
#define VS_BEGIN "void main(float2 a_pos, float2 a_uv, float4 a_col, out float4 o_pos : POSITION, out float2 v_uv : TEXCOORD0, out float2 v_ov1 : TEXCOORD1, out float2 v_ov2 : TEXCOORD3, out float v_ind : TEXCOORD2, out float4 v_col : COLOR) {"
#define FS_BEGIN "float4 main(float2 v_uv : TEXCOORD0, float2 v_ov1 : TEXCOORD1, float2 v_ov2 : TEXCOORD3, float v_ind : TEXCOORD2, float4 v_col : COLOR) : COLOR {"
#define FS_END "return c;}"
#else
#define FX_HEAD "#version 110\n#define MIX mix\n"
#define VS_BEGIN "attribute vec2 a_pos;attribute vec2 a_uv;attribute vec4 a_col;varying vec2 v_uv;varying vec2 v_ov1;varying vec2 v_ov2;varying float v_ind;varying vec4 v_col;\n#define o_pos gl_Position\nvoid main() {"
#define FS_BEGIN "varying vec2 v_uv;varying vec2 v_ov1;varying vec2 v_ov2;varying float v_ind;varying vec4 v_col;void main() {"
#define FS_END "gl_FragColor = c;}"
#endif
static const char vs_text[] = VS_BEGIN "o_pos = vec4(a_pos, 0.0, 1.0); v_uv = a_uv; v_col = a_col; v_ov1 = a_uv; v_ov2 = a_uv; v_ind = 0.0; }";
static const char fs_basic[] = "uniform sampler2D t;" FS_BEGIN "vec4 c = texture2D(t, v_uv) * v_col;" FS_END;
static const char fs_video[] =
    "uniform sampler2D samp0;uniform sampler2D samp1;uniform sampler2D samp2;uniform float fade;" FS_BEGIN
    "vec3 y = vec3(texture2D(samp0, v_uv).r - 0.0625, texture2D(samp1, v_uv).r - 0.5, texture2D(samp2, v_uv).r - 0.5);"
    "vec4 c = vec4(1.164 * y.x + 1.793 * y.z, 1.164 * y.x - 0.213 * y.y - 0.533 * y.z, 1.164 * y.x + 2.112 * y.y, fade);" FS_END;
/* The light one: the picture, with the paper blended on top ("overlay" blend, 30 %). */
static const char fs_light[] =
    "uniform sampler2D RenderTexture;\n#ifdef OVERLAY\nuniform sampler2D OverlayTexture;\n#endif\n" FS_BEGIN
    "vec4 c = texture2D(RenderTexture, v_uv); c.a = 1.0;\n#ifdef OVERLAY\n"
    "vec3 a = texture2D(OverlayTexture, v_ov1).rgb; vec3 p = a + (texture2D(OverlayTexture, v_ov2).rgb - a) * v_ind;"
    "vec3 dark = 2.0 * c.rgb * p; vec3 lit = vec3(1.0, 1.0, 1.0) - 2.0 * (vec3(1.0, 1.0, 1.0) - c.rgb) * (vec3(1.0, 1.0, 1.0) - p);"
    "vec3 mixed = dark + (lit - dark) * step(vec3(0.5, 0.5, 0.5), c.rgb); c.rgb = c.rgb * 0.7 + mixed * 0.3;\n#endif\n" FS_END;

/* The game's own texts, by kind of program: 0 plain, 1 with the paper overlay. */
static char *game_vs[2], *game_fs[2];
static void effects_keep(const char *t) {
    char **slot = strstr(t, "ftransform") ? &game_vs[strstr(t, "OverInd") != NULL]
                : strstr(t, "RenderTexture") ? &game_fs[strstr(t, "OverlayTexture") != NULL] : NULL;
    if (slot && !*slot) { size_t n = strlen(t) + 1; *slot = malloc(n); memcpy(*slot, t, n); }
}
static void add(char *out, size_t size, size_t *at, const char *t, size_t n) {
    if (*at + n >= size) return; /* too long: it will not compile, and the light one is used */
    memcpy(out + *at, t, n); *at += n; out[*at] = 0;
}
#define ADD(s) add(out, size, &at, (s), strlen(s))
/* The end of an "if(..._timer...){...}" (a distortion) that starts at p, or NULL if p is not one. */
static const char *distortion(const char *p, const char *end) {
    if (strncmp(p, "if(", 3) && strncmp(p, "if (", 4)) return NULL;
    const char *open = memchr(p, '{', (size_t)(end - p)), *timer = strstr(p, "_timer");
    if (!open || !timer || timer > open) return NULL;
    int depth = 0;
    for (const char *q = open; q < end; q++) if (*q == '{') depth++; else if (*q == '}' && !--depth) return q + 1;
    return NULL;
}
/* One of the game's shaders as one of ours. Returns NULL if it has not the expected shape.
 * still: without the distortions, for the frames that have none (they are costly even when off). */
static const char *effects_translate(const char *t, int vertex, int still) {
    static char buffer[2][16384]; char *out = buffer[vertex]; const size_t size = sizeof buffer[0]; size_t at = 0;
    const char *head_end = strstr(t, "void main"), *body = head_end ? strchr(head_end, '{') : NULL, *end = strrchr(t, '}');
    if (!body || end <= body) return NULL;
    char locals[512] = ""; int has_overlay = 0;
    for (const char *p = t; p < head_end;) { /* declarations: varyings become locals of main */
        const char *stop = memchr(p, ';', (size_t)(head_end - p)); if (!stop) break;
        while (p < stop && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) p++;
        size_t n = (size_t)(stop - p) + 1;
        if (!strncmp(p, "varying ", 8)) {
            if (strlen(locals) + n >= sizeof locals) return NULL;
            strncat(locals, p + 8, n - 8);
            const char *name = strstr(p, "OverInd"); has_overlay |= name && name < stop;
        } else add(out, size, &at, p, n);
        p = stop + 1;
    }
    ADD(vertex ? VS_BEGIN : FS_BEGIN);
    ADD(locals);
    if (vertex) ADD("vec4 tbp_uv; v_col = a_col;");
    else {
        ADD("vec4 tbp_uv = vec4(v_uv, 0.0, 1.0); vec4 tbp_c;");
        if (has_overlay) ADD("Pos1 = v_ov1; Pos2 = v_ov2; OverInd = v_ind;");
    }
    static const char *const swap[][2] = {{"gl_TexCoord[0]", "tbp_uv"}, {"gl_FragColor", "tbp_c"}, {"gl_Position", "o_pos"},
                                          {"ftransform()", "vec4(a_pos, 0.0, 1.0)"}, {"gl_MultiTexCoord0", "vec4(a_uv, 0.0, 1.0)"}};
    for (const char *p = body + 1; p < end;) {
        const char *skip = still ? distortion(p, end) : NULL;
        if (skip) { p = skip; continue; }
        size_t k = 0;
        while (k < sizeof swap / sizeof swap[0] && strncmp(p, swap[k][0], strlen(swap[k][0]))) k++;
        if (k < sizeof swap / sizeof swap[0]) { ADD(swap[k][1]); p += strlen(swap[k][0]); }
        else add(out, size, &at, p++, 1);
    }
    if (vertex) ADD(has_overlay ? "v_uv = tbp_uv.xy; v_ov1 = Pos1; v_ov2 = Pos2; v_ind = OverInd; }"
                                : "v_uv = tbp_uv.xy; v_ov1 = tbp_uv.xy; v_ov2 = tbp_uv.xy; v_ind = 0.0; }");
    else ADD("vec4 c = tbp_c;" FS_END);
    return out;
}
#undef ADD
