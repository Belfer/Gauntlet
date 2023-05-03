static const char* mathSrc = R"=====(
foreign class Vec3 {
	construct new(x, y, z) {}

	foreign length

	foreign static dot(a, b)
	foreign static cross(a, b)
}
)=====";