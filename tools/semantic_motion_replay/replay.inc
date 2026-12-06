// Included by semantic_motion_smoke.cpp inside its private namespace.
// Diagnostic only: fixed orthographic camera, independently rasterized self-depth.
namespace geo=ldgf::semantic::geometry;
using Point=std::array<double,3>;
std::vector<uint8_t> inputBytes(const std::filesystem::path& path,size_t limit){
 std::ifstream f(path,std::ios::binary|std::ios::ate);auto n=f.tellg();
 if(n<=0||uint64_t(n)>limit)throw std::runtime_error("invalid input size");
 std::vector<uint8_t> data(static_cast<size_t>(n));f.seekg(0);f.read(reinterpret_cast<char*>(data.data()),n);
 if(!f)throw std::runtime_error("input read failed");
 return data;
}
Point skinWorld(const Vertex& v,const std::vector<Affine>& palette){
 Point out{};
 for(unsigned j=0;j<4;++j)if(v.weights[j]){
  const auto& m=palette.at(v.joints[j]);
  for(unsigned r=0;r<3;++r)out[r]+=double(v.weights[j])*(double(m[r*4])*v.position[0]+double(m[r*4+1])*v.position[1]+double(m[r*4+2])*v.position[2]+m[r*4+3]);
 }
 for(double x:out)if(!std::isfinite(x)||std::abs(x)>1e8)throw std::runtime_error("world position invalid");
 return out;
}
Point projectPoint(const Point& p,const float* m){
 Point q{};
 for(unsigned r=0;r<3;++r)q[r]=double(m[r*4])*p[0]+double(m[r*4+1])*p[1]+double(m[r*4+2])*p[2]+m[r*4+3];
 return {(q[0]+1)*W*.5,(1-q[1])*H*.5,q[2]};
}
double edge(const Point& a,const Point& b,double x,double y){return (b[0]-a[0])*(y-a[1])-(b[1]-a[1])*(x-a[0]);}
struct Reference {
 std::vector<float> depth;
 std::vector<std::array<double,2>> motion;
 std::vector<uint8_t> interior;
 Reference():depth(size_t(W)*H,1.f),motion(size_t(W)*H),interior(size_t(W)*H){}
};
Reference raster(const std::vector<Point>& p,const std::vector<Point>& prev,const std::vector<uint32_t>& indices){
 Reference out;
 for(size_t i=0;i<indices.size();i+=3){
  auto ia=indices[i],ib=indices[i+1],ic=indices[i+2];
  const auto& a=p[ia];const auto& b=p[ib];const auto& c=p[ic];
  double area=edge(a,b,c[0],c[1]);if(std::abs(area)<1e-10)continue;
  int x0=std::max(0,int(std::floor(std::min({a[0],b[0],c[0]})))),x1=std::min(int(W)-1,int(std::ceil(std::max({a[0],b[0],c[0]}))));
  int y0=std::max(0,int(std::floor(std::min({a[1],b[1],c[1]})))),y1=std::min(int(H)-1,int(std::ceil(std::max({a[1],b[1],c[1]}))));
  for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x){
   double u=edge(b,c,x+.5,y+.5)/area,v=edge(c,a,x+.5,y+.5)/area,w=1-u-v;
   if(std::min({u,v,w})<-1e-10)continue;
   double z=u*a[2]+v*b[2]+w*c[2];size_t pos=size_t(y)*W+x;
   if(z<0||z>=out.depth[pos])continue;
   out.depth[pos]=float(z);out.interior[pos]=std::min({u,v,w})>.015;
   const auto& pa=prev[ia];const auto& pb=prev[ib];const auto& pc=prev[ic];
   out.motion[pos]={u*pa[0]+v*pb[0]+w*pc[0]-(x+.5),u*pa[1]+v*pb[1]+w*pc[1]-(y+.5)};
  }
 }
 return out;
}
void replay(const std::filesystem::path& vs,const std::filesystem::path& fs,const std::filesystem::path& out,
            const std::filesystem::path& meshPath,const std::filesystem::path& pairPath,bool validate){
 W=512;H=384;const size_t N=size_t(W)*H;
 auto raw=inputBytes(meshPath,128u*1024*1024);auto mesh=geo::decode(raw.data(),raw.size());
 if(!mesh)throw std::runtime_error("LDG1 validation failed");
 auto pair=inputBytes(pairPath,64*1024);
 if(pair.size()<124||std::memcmp(pair.data(),"LDP1",4))throw std::runtime_error("pair header");
 uint32_t h[6];std::memcpy(h,pair.data()+4,24);const auto count=h[3];
 if(h[0]!=mesh->revision.checksum||(h[2]!=0&&h[2]!=2)||count!=mesh->bind.size()||
    !h[4]||h[4]==UINT32_MAX||h[5]!=h[4]+1||pair.size()!=124+96ull*count||
    std::memcmp(pair.data()+28,mesh->revision.hashes.data(),96))throw std::runtime_error("pair revision/count/view mismatch");
 std::vector<Affine> oldRaw(count),nowRaw(count),oldPose(count),nowPose(count);
 std::memcpy(oldRaw.data(),pair.data()+124,count*48u);std::memcpy(nowRaw.data(),pair.data()+124+count*48u,count*48u);
 auto space=h[2]==0?geo::Space::BoneToWorld:geo::Space::PoseToWorld;
 if(!geo::normalize(*mesh,space,oldRaw.data(),count,oldPose.data())||!geo::normalize(*mesh,space,nowRaw.data(),count,nowPose.data()))throw std::runtime_error("palette normalization failed");
 std::vector<uint32_t> indices;uint32_t skipped=0;
 for(const auto& range:mesh->ranges)if(h[1]/range.base%range.models==range.model&&range.count){
  if(range.special){++skipped;continue;}
  indices.insert(indices.end(),mesh->indices.begin()+range.first,mesh->indices.begin()+range.first+range.count);
 }
 if(indices.empty())throw std::runtime_error("no ordinary selected geometry");
 std::vector<Point> a(mesh->vertices.size()),b(mesh->vertices.size());
 std::vector<uint8_t> seen(mesh->vertices.size());
 Point lo{1e30,1e30,1e30},hi{-1e30,-1e30,-1e30};
 for(auto i:indices)if(!seen[i]){
  seen[i]=1;a[i]=skinWorld(mesh->vertices[i],nowPose);b[i]=skinWorld(mesh->vertices[i],oldPose);
  for(unsigned k=0;k<3;++k){lo[k]=std::min({lo[k],a[i][k],b[i][k]});hi[k]=std::max({hi[k],a[i][k],b[i][k]});}
 }
 unsigned horizontal=(hi[0]-lo[0]>=hi[1]-lo[1])?0:1,depthAxis=1-horizontal;
 double scale=1.6/std::max({hi[horizontal]-lo[horizontal],(hi[2]-lo[2])*W/H,1e-3});
 double dz=.8/std::max(hi[depthAxis]-lo[depthAxis],1e-3);
 CameraPair cp{};cp.current[horizontal]=float(scale);cp.current[3]=float(-scale*(hi[horizontal]+lo[horizontal])*.5);
 cp.current[6]=float(scale*W/H);cp.current[7]=float(-scale*W/H*(hi[2]+lo[2])*.5);
 cp.current[8+depthAxis]=float(dz);cp.current[11]=float(.5-dz*(hi[depthAxis]+lo[depthAxis])*.5);cp.current[15]=1;
 std::copy(cp.current,cp.current+16,cp.previous);cp.limits[0]=cp.limits[1]=count;cp.limits[2]=W;cp.limits[3]=H;
 cp.policy[0]=.0002f;cp.policy[1]=.003f;
 for(size_t i=0;i<seen.size();++i)if(seen[i]){
  a[i]=projectPoint(a[i],cp.current);b[i]=projectPoint(b[i],cp.previous);
  for(double v:a[i])if(!std::isfinite(v)||std::abs(v)>1e6)throw std::runtime_error("projection invalid");
  for(double v:b[i])if(!std::isfinite(v)||std::abs(v)>1e6)throw std::runtime_error("projection invalid");
 }
 auto ref=raster(a,b,indices),oldRef=raster(b,a,indices);
 std::filesystem::create_directories(out);Driver d(validate);
 Buffer vb(d,mesh->vertices.size()*sizeof(Vertex),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT),
 ib(d,indices.size()*4,VK_BUFFER_USAGE_INDEX_BUFFER_BIT),camera(d,sizeof(cp),VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT),
 cur(d,count*48u,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT),prev(d,count*48u,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT),
 zUpload(d,N*4),oldUpload(d,N*4),mvRead(d,N*8),maskRead(d,N);
 std::memcpy(vb.mapped,mesh->vertices.data(),mesh->vertices.size()*sizeof(Vertex));std::memcpy(ib.mapped,indices.data(),indices.size()*4);
 std::memcpy(camera.mapped,&cp,sizeof(cp));std::memcpy(cur.mapped,nowPose.data(),count*48u);std::memcpy(prev.mapped,oldPose.data(),count*48u);
 std::memcpy(zUpload.mapped,ref.depth.data(),N*4);std::memcpy(oldUpload.mapped,oldRef.depth.data(),N*4);
 Image z(d,VK_FORMAT_R32_SFLOAT,VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT),
 old(d,VK_FORMAT_R32_SFLOAT,VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT),
 motion(d,VK_FORMAT_R32G32_SFLOAT,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT),
 mask(d,VK_FORMAT_R8_UINT,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
 Pipeline pipeline(d,motion,mask,z,old,camera,cur,prev,vs,fs);
 d.begin();z.upload(zUpload,true);old.upload(oldUpload,true);pipeline.draw(vb,ib,{0,0,count,1},uint32_t(indices.size()));
 motion.read(mvRead);mask.read(maskRead);
 VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};barrier.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;barrier.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
 vkCmdPipelineBarrier(d.cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&barrier,0,nullptr,0,nullptr);d.submit();
 const auto* m=static_cast<const uint8_t*>(maskRead.mapped);const auto* v=static_cast<const float*>(mvRead.mapped);
 std::array<size_t,3> counts{};size_t compared=0,agree=0,moving=0,refPixels=0;double maxMotion=0,sumError=0,maxError=0;
 std::ofstream ppm(out/"motion.ppm",std::ios::binary),dep(out/"self-depth.ppm",std::ios::binary);
 ppm<<"P6\n"<<W<<" "<<H<<"\n255\n";dep<<"P6\n"<<W<<" "<<H<<"\n255\n";
 for(size_t i=0;i<N;++i){
  if(m[i]>2||!std::isfinite(v[i*2])||!std::isfinite(v[i*2+1]))throw std::runtime_error("invalid GPU output");
  ++counts[m[i]];refPixels+=ref.depth[i]<1;
  double mag=std::hypot(v[i*2],v[i*2+1]);maxMotion=std::max(maxMotion,mag);moving+=m[i]==2&&mag>.01;
  if(m[i]==2&&ref.interior[i]){
   double err=std::hypot(v[i*2]-ref.motion[i][0],v[i*2+1]-ref.motion[i][1]);
   ++compared;agree+=err<.05;sumError+=err;maxError=std::max(maxError,err);
  }
  uint8_t rgb[3]={16,16,16};if(m[i]==1){rgb[0]=240;rgb[1]=170;rgb[2]=30;}
  if(m[i]==2){rgb[0]=uint8_t(std::clamp(128+v[i*2]*8,0.f,255.f));rgb[1]=uint8_t(std::clamp(128+v[i*2+1]*8,0.f,255.f));rgb[2]=200;}
  ppm.write(reinterpret_cast<const char*>(rgb),3);
  uint8_t shade=ref.depth[i]<1?uint8_t(std::clamp((1-ref.depth[i])*255,0.f,255.f)):0;uint8_t gray[]={shade,shade,shade};dep.write(reinterpret_cast<const char*>(gray),3);
 }
 if(!ppm||!dep||validationErrors||!refPixels||!counts[2])throw std::runtime_error("empty/invalid replay output");
 std::ofstream report(out/"report.json");
 report<<"{\"scope\":\"orthographic model-only self-depth; not native scene motion\",\"validation_enabled\":"<<(validate?"true":"false")
 <<",\"validation_errors\":"<<validationErrors.load()<<",\"checksum\":"<<h[0]<<",\"previous_view\":"<<h[4]<<",\"current_view\":"<<h[5]
 <<",\"bones\":"<<count<<",\"triangles\":"<<indices.size()/3<<",\"skipped_special_ranges\":"<<skipped
 <<",\"reference_pixels\":"<<refPixels<<",\"uncovered\":"<<counts[0]<<",\"untrusted\":"<<counts[1]<<",\"valid\":"<<counts[2]
 <<",\"moving_pixels\":"<<moving<<",\"max_motion_pixels\":"<<maxMotion<<",\"interior_compared\":"<<compared<<",\"interior_agree_0_05px\":"<<agree
 <<",\"mean_error_pixels\":"<<(compared?sumError/compared:0)<<",\"max_error_pixels\":"<<maxError<<"}\n";
 if(!report)throw std::runtime_error("report write");
 std::cout<<"replay valid="<<counts[2]<<" moving="<<moving<<" interior agreement="<<agree<<"/"<<compared<<"\n";
}
