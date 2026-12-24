float evaluate(inout MaskContext context)
{
	vec2 gradient = TerrainGradient(context.uv);
	float aspect = mod(degrees(atan(gradient.y, gradient.x)) + 360.0, 360.0);
	// Flat ground faces no direction.
	return DirectionMask(aspect) * smoothstep(0.01, 0.05, length(gradient));
}
