#version 450
// Bind-pose geometry + two owned bind-to-world palettes. Rigid geometry uses
// one bone at weight 1. Positive-height Vulkan viewport; D3D clip Y flipped once.
layout(location=0) in vec3 bindPosition;
layout(location=1) in uvec4 joints;
layout(location=2) in vec4 weights;
layout(std140,binding=0) uniform CameraPair {
  vec4 currentRows[4];
  vec4 previousRows[4];
  uvec4 limits; // current matrix count, previous count, width, height
  vec4 policy; // current depth tolerance, previous depth tolerance, unused, unused
} camera;
layout(std430,binding=1) readonly buffer CurrentPalette { vec4 rows[]; } now;
layout(std430,binding=2) readonly buffer PreviousPalette { vec4 rows[]; } before;
layout(push_constant) uniform Draw {
  uint currentBase; uint previousBase; uint count; uint historyValid;
} draw;
layout(location=0) out vec4 prevClip;
layout(location=1) out float historyOK;
layout(location=2) out float currentOK;
#ifdef LDGF_HOST_DIAGNOSTIC
layout(location=3) out vec4 cameraOnlyClip;
#endif
bool finite4(vec4 v){return !any(isnan(v))&&!any(isinf(v));}
vec4 project(vec4 r[4],vec4 p){return vec4(dot(r[0],p),dot(r[1],p),dot(r[2],p),dot(r[3],p));}
void main(){
  gl_Position=vec4(2,2,2,1);prevClip=vec4(0);historyOK=0;currentOK=0;
#ifdef LDGF_HOST_DIAGNOSTIC
  cameraOnlyClip=vec4(0);
#endif
  if(draw.count==0u||draw.currentBase>camera.limits.x||draw.count>camera.limits.x-draw.currentBase||
     camera.limits.x>uint(now.rows.length())/3u)return;
  bool previousAvailable=draw.historyValid==1u&&draw.previousBase<=camera.limits.y&&
      draw.count<=camera.limits.y-draw.previousBase&&camera.limits.y<=uint(before.rows.length())/3u;
  if(!finite4(weights)||any(lessThan(weights,vec4(0)))||any(greaterThan(weights,vec4(1)))||
     abs(dot(weights,vec4(1))-1)>1e-4)return;
  vec4 local=vec4(bindPosition,1);if(!finite4(local))return;
  vec3 c=vec3(0),p=vec3(0);
  for(uint i=0u;i<4u;i++){
    if(weights[i]==0)continue;
    if(joints[i]>=draw.count)return;
    uint n=(draw.currentBase+joints[i])*3u;
    c+=weights[i]*vec3(dot(now.rows[n],local),dot(now.rows[n+1u],local),dot(now.rows[n+2u],local));
    if(previousAvailable){
      uint o=(draw.previousBase+joints[i])*3u;
      p+=weights[i]*vec3(dot(before.rows[o],local),dot(before.rows[o+1u],local),dot(before.rows[o+2u],local));
    }
  }
  vec4 clip=project(camera.currentRows,vec4(c,1));
  if(!finite4(clip))return;
  gl_Position=vec4(clip.x,-clip.y,clip.z,clip.w);currentOK=1;
#ifdef LDGF_HOST_DIAGNOSTIC
  cameraOnlyClip=project(camera.previousRows,vec4(c,1));
#endif
  if(previousAvailable){prevClip=project(camera.previousRows,vec4(p,1));historyOK=finite4(prevClip)?1:0;}
}
