#version 450
// Color attachments: RG32F velocity, R8_UINT coverage (0=uncovered,
// 1=current geometry but history untrusted, 2=validated motion).
// Must use same current-view dimensions and depth convention as native scene.
layout(std140,binding=0) uniform CameraPair {
  vec4 currentRows[4]; vec4 previousRows[4]; uvec4 limits; vec4 policy;
} camera;
layout(binding=3) uniform sampler2D currentDepth;
layout(binding=4) uniform sampler2D previousDepth;
layout(location=0) in vec4 prevClip;
layout(location=1) in float historyOK;
layout(location=2) in float currentOK;
layout(location=0) out vec2 velocity;
layout(location=1) out uint coverage;
bool finite4(vec4 v){return !any(isnan(v))&&!any(isinf(v));}
void main(){
  ivec2 size=ivec2(camera.limits.zw),q=ivec2(gl_FragCoord.xy);
  if(currentOK<0.999999||any(lessThan(q,ivec2(0)))||any(greaterThanEqual(q,size))||
     any(notEqual(textureSize(currentDepth,0),size)))discard;
  float z=texelFetch(currentDepth,q,0).r;
  float tol=camera.policy.x;
  if(isnan(z)||isinf(z)||z<0||z>1||isnan(tol)||isinf(tol)||tol<0||abs(gl_FragCoord.z-z)>tol)discard;
  velocity=vec2(0);coverage=1u;
  if(historyOK<0.999999||!finite4(prevClip)||prevClip.w<=1e-8||
     any(notEqual(textureSize(previousDepth,0),size)))return;
  vec3 ndc=prevClip.xyz/prevClip.w;
  if(ndc.z<0||ndc.z>1||any(lessThan(ndc.xy,vec2(-1)))||any(greaterThan(ndc.xy,vec2(1))))return;
  vec2 p=vec2(ndc.x+1,1-ndc.y)*0.5*vec2(size);
  if(any(lessThan(p,vec2(0)))||any(greaterThanEqual(p,vec2(size))))return;
  float old=texelFetch(previousDepth,ivec2(p),0).r;tol=camera.policy.y;
  if(isnan(old)||isinf(old)||old<0||old>1||isnan(tol)||isinf(tol)||tol<0||abs(old-ndc.z)>tol)return;
  velocity=p-gl_FragCoord.xy;coverage=2u;
}
