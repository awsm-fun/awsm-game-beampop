
void main() {
    bp_dx = dFdx(v_metres);
    bp_dy = dFdy(v_metres);
    vec3 n = normalize(v_normal);
    bp_pixel_color = bp_shade(Surface(
        bp_draw.ink,
        bp_draw.kind,
        bp_draw.age,
        bp_draw.seed,
        bp_draw.formed,
        v_world,
        gl_FrontFacing ? n : -n,
        normalize(bp_eye() - v_world),
        v_color,
        v_metres,
        v_part
    ));
#ifdef INSTANCED
    bp_pixel_color.rgb *= v_color.rgb;
#endif
}
