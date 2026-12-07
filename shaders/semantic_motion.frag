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
#ifdef LDGF_HOST_DIAGNOSTIC
layout(location=3) in vec4 cameraOnlyClip;
layout(binding=5) uniform sampler2D lateDepth;
layout(push_constant) uniform Draw {uint currentBase;uint previousBase;uint count;uint historyValid;uint mode;} draw;
layout(location=0) out vec4 velocity;
#else
layout(location=0) out vec2 velocity;
#endif
layout(location=1) out uint coverage;
bool finite4(vec4 v){return !any(isnan(v))&&!any(isinf(v));}
void main(){
  ivec2 size=ivec2(camera.limits.zw),q=ivec2(gl_FragCoord.xy);
  if(currentOK<0.999999||any(lessThan(q,ivec2(0)))||any(greaterThanEqual(q,size))||
     any(notEqual(textureSize(currentDepth,0),size)))discard;
#ifdef LDGF_HOST_DIAGNOSTIC
  if(draw.mode==0u){float z=texelFetch(currentDepth,q,0).r;float late=camera.policy.z>0.5?texelFetch(lateDepth,q,0).r:-1.0;velocity=vec4(gl_FragCoord.z,z,late,camera.policy.z);coverage=1u;return;}
#endif
  float z=texelFetch(currentDepth,q,0).r;
  float tol=camera.policy.x;
#ifdef LDGF_HOST_DIAGNOSTIC
  if(z>=0.999999)discard;
#endif
  if(isnan(z)||isinf(z)||z<0||z>1||isnan(tol)||isinf(tol)||tol<0||abs(gl_FragCoord.z-z)>tol)discard;
#ifdef LDGF_HOST_DIAGNOSTIC
  velocity=vec4(0);
#else
  velocity=vec2(0);
#endif
  coverage=1u;
  if(historyOK<0.999999||!finite4(prevClip)||prevClip.w<=1e-8||
     any(notEqual(textureSize(previousDepth,0),size)))return;
  vec3 ndc=prevClip.xyz/prevClip.w;
  if(ndc.z<0||ndc.z>1||any(lessThan(ndc.xy,vec2(-1)))||any(greaterThan(ndc.xy,vec2(1))))return;
  vec2 p=vec2(ndc.x+1,1-ndc.y)*0.5*vec2(size);
  if(any(lessThan(p,vec2(0)))||any(greaterThanEqual(p,vec2(size))))return;
  float old=texelFetch(previousDepth,ivec2(p),0).r;tol=camera.policy.y;
  if(isnan(old)||isinf(old)||old<0||old>1||isnan(tol)||isinf(tol)||tol<0||abs(old-ndc.z)>tol)return;
#ifdef LDGF_HOST_DIAGNOSTIC
  vec2 cameraMotion=vec2(1e20);
  if(finite4(cameraOnlyClip)&&cameraOnlyClip.w>1e-8){
    vec2 uv=vec2(cameraOnlyClip.x/cameraOnlyClip.w+1,1-cameraOnlyClip.y/cameraOnlyClip.w)*.5*vec2(size);
    if(!any(isnan(uv))&&!any(isinf(uv))&&all(lessThan(abs(uv),vec2(1e8))))cameraMotion=uv-gl_FragCoord.xy;
  }
  velocity=vec4(p-gl_FragCoord.xy,cameraMotion);
#else
  velocity=p-gl_FragCoord.xy;
#endif
  coverage=2u;
}
