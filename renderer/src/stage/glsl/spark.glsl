// Splinters. The colour comes per instance.
vec3 n = normalize(surface.world_normal);
float facing = abs(dot(n, surface.surface_to_camera));
return vec4(vec3(5.0) * (0.35 + 0.65 * facing), 1.0);
