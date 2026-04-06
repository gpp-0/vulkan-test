#version 300 es
#define TWO_PI 6.283185307179586
#define a 16.0
#define speed 0.2

#define expz(v) exp(v.x) * vec2(cos(v.y), sin(v.y))
#define logz(v) vec2(log(length(v)), atan(v.y, v.x))

precision mediump float;
precision mediump sampler2D;

in vec2 uv;
out vec4 out_color;

uniform float u_time;
uniform sampler2D u_textures[16];

void main(){
    vec2 z0 = vec2(0.0, TWO_PI * (speed * u_time - floor(speed * u_time))); 
    vec2 v = vec2(TWO_PI, log(a));
    float t = atan(v.y, v.x);
    mat2 m = mat2(cos(t), -sin(t), sin(t), cos(t));

    vec2 z = 2.0 * uv - 1.0;
    z = logz(z);
    z = z - z0;
    z = length(v) * z / TWO_PI;
    z = m * z;
    z = z + z0;
    z = vec2(log(a) * floor(-(z.x + log(max(abs(sin(z.y)), abs(cos(z.y))))) / log(a)), 0) + z;
    z = expz(z);
    z = (z + 1.0) / 2.0;
    out_color = texture(u_textures[0], z);
}