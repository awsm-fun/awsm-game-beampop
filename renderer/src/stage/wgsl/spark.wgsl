// Splinters. The colour comes per instance.
let n = normalize(input.world_normal);
let facing = abs(dot(n, input.surface_to_camera));
return OpaqueShadingOutput(vec3<f32>(5.0) * (0.35 + 0.65 * facing), 1.0);
