#include "contact.hpp"
#include "closet.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <thread>

namespace closet {
namespace {
Vec3 sub(Vec3 a,Vec3 b) {return {a.x-b.x,a.y-b.y,a.z-b.z};}
Vec3 cross(Vec3 a,Vec3 b) {return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
float dot(Vec3 a,Vec3 b) {return a.x*b.x+a.y*b.y+a.z*b.z;}
Vec3 offset(Vec3 p,Vec3 n,float d) {return {p.x+d*n.x,p.y+d*n.y,p.z+d*n.z};}
float mix(float a,float b,float t) {return a+t*(b-a);}
float crossXZ(Vec3 a,Vec3 b) {return a.x*b.z-a.z*b.x;}
constexpr int radialSteps=96;
constexpr float tau=6.28318530718f;

struct Section {
    Vec3 center{};
    std::array<float,radialSteps> radii{};
};

struct BoundsXZ {
    float minX=1e4f,maxX=-1e4f,minZ=1e4f,maxZ=-1e4f;
    void include(Vec3 p) {
        minX=std::min(minX,p.x); maxX=std::max(maxX,p.x);
        minZ=std::min(minZ,p.z); maxZ=std::max(maxZ,p.z);
    }
    Vec3 center(Vec3 fallback) const {
        return minX>maxX ? fallback : Vec3{(minX+maxX)*.5f,fallback.y,(minZ+maxZ)*.5f};
    }
};

void fitSection(Section& section,std::vector<Vec3>& points,std::vector<Vec3>& hull) {
    if(points.size()<3) return;
    std::sort(points.begin(),points.end(),[](Vec3 a,Vec3 b) {return a.x==b.x?a.z<b.z:a.x<b.x;});
    // A closed panel surrounds both legs and spans small concavities between the breasts.
    hull.clear();
    for(int pass:{0,1}) {
        const size_t start=hull.size();
        for(size_t j=0;j<points.size();++j) {
            Vec3 p=points[pass?points.size()-1-j:j];
            while(hull.size()>=start+2 && crossXZ(sub(hull.back(),hull[hull.size()-2]),sub(p,hull.back()))<=0)
                hull.pop_back();
            hull.push_back(p);
        }
        hull.pop_back();
    }
    if(hull.size()<3) return;
    // The mean of the convex vertices lies inside even a narrow, tilted section.
    for(Vec3 p:hull){section.center.x+=p.x;section.center.z+=p.z;}
    section.center.x/=hull.size(); section.center.z/=hull.size();
    static const auto rays=[] {
        std::array<Vec3,radialSteps> result;
        for(int j=0;j<radialSteps;++j) result[j]={std::cos(j*tau/radialSteps),0,std::sin(j*tau/radialSteps)};
        return result;
    }();
    section.radii.fill(std::numeric_limits<float>::infinity());
    hull.push_back(hull.front());
    for(size_t i=1;i<hull.size();++i) {
        const Vec3 a=sub(hull[i-1],section.center),edge=sub(hull[i],hull[i-1]);
        const float intercept=crossXZ(a,edge);
        for(int j=0;j<radialSteps;++j) {
            const float outward=crossXZ(rays[j],edge);
            if(outward>0) section.radii[j]=std::min(section.radii[j],intercept/outward);
        }
    }
}

struct Triangle {
    Vec3 a,b,c,ab,bc,ca,normal;
    float invAB,invBC,invCA;

    Triangle(Vec3 a,Vec3 b,Vec3 c) : a(a),b(b),c(c),ab(sub(b,a)),bc(sub(c,b)),ca(sub(a,c)),
        normal(cross(ab,bc)),invAB(1.f/std::max(1e-20f,dot(ab,ab))),
        invBC(1.f/std::max(1e-20f,dot(bc,bc))),invCA(1.f/std::max(1e-20f,dot(ca,ca))) {
        float n=std::sqrt(dot(normal,normal));
        if(n>0) normal={normal.x/n,normal.y/n,normal.z/n};
    }
    float squaredDistance(Vec3 p) const {
        auto edgeDistance=[](Vec3 edge,Vec3 delta,float reciprocal) {
            Vec3 d=offset(delta,edge,-std::clamp(dot(delta,edge)*reciprocal,0.f,1.f));
            return dot(d,d);
        };
        Vec3 pa=sub(p,a),pb=sub(p,b),pc=sub(p,c);
        if(dot(cross(ab,pa),normal)<0 || dot(cross(bc,pb),normal)<0 || dot(cross(ca,pc),normal)<0)
            return std::min({edgeDistance(ab,pa,invAB),edgeDistance(bc,pb,invBC),edgeDistance(ca,pc,invCA)});
        float h=dot(pa,normal);
        return h*h;
    }

    Vec3 closestPoint(Vec3 p) const {
        const Vec3 pa=sub(p,a),pb=sub(p,b),pc=sub(p,c);
        if(dot(cross(ab,pa),normal)>=0 && dot(cross(bc,pb),normal)>=0 && dot(cross(ca,pc),normal)>=0)
            return offset(p,normal,-dot(pa,normal));
        const Vec3 edges[]={offset(a,ab,std::clamp(dot(pa,ab)*invAB,0.f,1.f)),
                            offset(b,bc,std::clamp(dot(pb,bc)*invBC,0.f,1.f)),
                            offset(c,ca,std::clamp(dot(pc,ca)*invCA,0.f,1.f))};
        return *std::min_element(std::begin(edges),std::end(edges),[&](Vec3 u,Vec3 v) {
            const Vec3 du=sub(p,u),dv=sub(p,v);
            return dot(du,du)<dot(dv,dv);
        });
    }

    bool cut(const Triangle& other,Vec3 axis,float& lo,float& hi) const {
        const Vec3 points[]={a,b,c};
        float distances[3];
        for(int i=0;i<3;++i) distances[i]=dot(other.normal,sub(points[i],other.a));
        const auto limits=std::minmax_element(std::begin(distances),std::end(distances));
        if(*limits.first>=-2e-6f || *limits.second<=2e-6f) return false;
        lo=std::numeric_limits<float>::infinity();
        hi=-lo;
        for(int i=0;i<3;++i) {
            const int j=(i+1)%3;
            if((distances[i]<0)==(distances[j]<0)) continue;
            const float t=distances[i]/(distances[i]-distances[j]);
            const float position=mix(dot(axis,points[i]),dot(axis,points[j]),t);
            lo=std::min(lo,position);
            hi=std::max(hi,position);
        }
        return true;
    }
};

class PosedSurface {
    struct Face { Triangle triangle; Vec3 lo,hi; };
    struct Bin { std::vector<int> nearby,close; };
    struct Ray { int hits=0; float front,back; };
    static constexpr float cell=.020f,search=.026f,gap=.006f;
    float x0,y0;
    int nx,ny;
    std::vector<Face> faces;
    std::vector<Bin> bins;

    int column(float x) const { return int(std::floor((x-x0)/cell)); }
    int row(float y) const { return int(std::floor((y-y0)/cell)); }
    const Bin* bin(Vec3 p) const {
        const int x=column(p.x),y=row(p.y);
        return x>=0 && x<nx && y>=0 && y<ny ? &bins[y*nx+x] : nullptr;
    }

    Ray ray(const Bin& bin,Vec3 p) const {
        constexpr float infinity=std::numeric_limits<float>::infinity();
        Ray result{0,infinity,-infinity};
        // Consistent offsets avoid counting coincident triangle edges twice.
        p.x+=.0000007f; p.y+=.0000003f;
        for(int index:bin.close) {
            const Face& face=faces[index];
            if(p.x<face.lo.x || p.x>face.hi.x || p.y<face.lo.y || p.y>face.hi.y) continue;
            const auto& t=face.triangle;
            if(std::abs(t.normal.z)<1e-8f) continue;
            const Vec3 corners[]={t.a,t.b,t.c};
            bool covers=false;
            for(int k=0;k<3;++k) {
                Vec3 a=corners[k],b=corners[(k+1)%3];
                if(a.y>b.y) std::swap(a,b);
                if((a.y>p.y)!=(b.y>p.y) && p.x<a.x+(p.y-a.y)*(b.x-a.x)/(b.y-a.y)) covers=!covers;
            }
            if(!covers) continue;
            const float z=p.z+dot(t.normal,sub(t.a,p))/t.normal.z;
            if(z>p.z) { ++result.hits; result.front=std::min(z,result.front); }
            else result.back=std::max(z,result.back);
        }
        return result;
    }

    static Vec3 exitAlongRay(Vec3 p,Ray r) {
        if(r.front-p.z<p.z-r.back) p.z=r.front+gap;
        else if(std::isfinite(r.back)) p.z=r.back-gap;
        return p;
    }

public:
    PosedSurface(const Mesh& body,float top) {
        float highX;
        x0=highX=body.positions.front().x;
        y0=body.positions.front().y;
        for(Vec3 p:body.positions) {
            x0=std::min(x0,p.x); highX=std::max(highX,p.x);
            y0=std::min(y0,p.y);
        }
        x0-=search; y0-=search;
        nx=column(highX+search)+1;
        ny=std::max(1,row(top+search)+1);
        bins.resize(size_t(nx)*ny);
        faces.reserve(body.triangles.size());
        for(auto indices:body.triangles) {
            const Vec3 a=body.positions[indices[0]],b=body.positions[indices[1]],c=body.positions[indices[2]];
            const Vec3 lo{std::min({a.x,b.x,c.x}),std::min({a.y,b.y,c.y}),std::min({a.z,b.z,c.z})};
            if(lo.y>top+search) continue;
            const Vec3 hi{std::max({a.x,b.x,c.x}),std::max({a.y,b.y,c.y}),std::max({a.z,b.z,c.z})};
            const Triangle triangle(a,b,c);
            if(dot(triangle.normal,triangle.normal)<.5f) continue;
            const int index=int(faces.size());
            for(int y=std::max(0,row(lo.y-search));y<=std::min(ny-1,row(hi.y+search));++y)
                for(int x=std::max(0,column(lo.x-search));x<=std::min(nx-1,column(hi.x+search));++x)
                    bins[y*nx+x].nearby.push_back(index);
            for(int y=std::max(0,row(lo.y-gap));y<=std::min(ny-1,row(hi.y+gap));++y)
                for(int x=std::max(0,column(lo.x-gap));x<=std::min(nx-1,column(hi.x+gap));++x)
                    bins[y*nx+x].close.push_back(index);
            faces.push_back({triangle,lo,hi});
        }
    }

    Vec3 project(Vec3 p,bool insideOnly=false) const {
        const Bin* candidates=bin(p);
        if(!candidates) return p;
        const Ray crossings=ray(*candidates,p);
        const bool inside=crossings.hits%2!=0;
        if(insideOnly && !inside) return p;
        const Triangle* nearest=nullptr;
        Vec3 point{};
        float best=inside ? search*search : gap*gap;
        for(int index:(inside ? candidates->nearby : candidates->close)) {
            const Face& f=faces[index];
            const float dx=std::max({0.f,f.lo.x-p.x,p.x-f.hi.x});
            const float dy=std::max({0.f,f.lo.y-p.y,p.y-f.hi.y});
            const float dz=std::max({0.f,f.lo.z-p.z,p.z-f.hi.z});
            if(dx*dx+dy*dy+dz*dz>=best) continue;
            const Vec3 q=f.triangle.closestPoint(p),d=sub(p,q);
            const float d2=dot(d,d);
            if(d2<best) { best=d2; nearest=&f.triangle; point=q; }
        }
        if(!nearest) return inside ? exitAlongRay(p,crossings) : p;
        const Vec3 result=best<1e-14f ? offset(point,nearest->normal,gap) :
                          offset(point,sub(p,point),(inside ? -gap : gap)/std::sqrt(best));
        const Bin* displaced=bin(result);
        if(displaced) {
            const Ray next=ray(*displaced,result);
            if(next.hits%2!=0) return exitAlongRay(result,next);
        }
        return result;
    }

    Vec3 faceCorrection(Vec3 a,Vec3 b,Vec3 c) const {
        const Vec3 lo{std::min({a.x,b.x,c.x}),std::min({a.y,b.y,c.y}),std::min({a.z,b.z,c.z})};
        const Vec3 hi{std::max({a.x,b.x,c.x}),std::max({a.y,b.y,c.y}),std::max({a.z,b.z,c.z})};
        const Triangle cloth(a,b,c);
        Vec3 correction{};
        float best=std::numeric_limits<float>::infinity();
        int bestIndex=std::numeric_limits<int>::max();
        auto check=[&](const Bin& candidates) {
            for(int index:candidates.close) {
                const Face& f=faces[index];
                if(hi.x<=f.lo.x || lo.x>=f.hi.x || hi.y<=f.lo.y || lo.y>=f.hi.y || hi.z<=f.lo.z || lo.z>=f.hi.z) continue;
                const auto& skin=f.triangle;
                const Vec3 axis=cross(cloth.normal,skin.normal);
                float a0,a1,b0,b1;
                if(!cloth.cut(skin,axis,a0,a1) || !skin.cut(cloth,axis,b0,b1) ||
                   std::min(a1,b1)-std::max(a0,b0)<=2e-6f*std::sqrt(dot(axis,axis))) continue;
                const float penetration=-std::min({dot(skin.normal,sub(a,skin.a)),dot(skin.normal,sub(b,skin.a)),
                                                   dot(skin.normal,sub(c,skin.a))});
                if(penetration>best || (penetration==best && index>=bestIndex)) continue;
                best=penetration;
                bestIndex=index;
                correction=offset({},skin.normal,std::min(.012f,penetration+.002f));
            }
        };
        // The bins include a gap margin, which avoids duplicate checks on small faces.
        const int y0=std::max(0,row(lo.y+gap)),y1=std::min(ny-1,row(std::max(lo.y+gap,hi.y-gap)));
        const int x0=std::max(0,column(lo.x+gap)),x1=std::min(nx-1,column(std::max(lo.x+gap,hi.x-gap)));
        for(int y=y0;y<=y1;++y)
            for(int x=x0;x<=x1;++x) check(bins[y*nx+x]);
        return correction;
    }
};
}

void separatePosedCloth(const Mesh& body,Mesh& cloth,Mesh* other) {
    if(body.positions.empty()) return;
    float top=-std::numeric_limits<float>::infinity();
    for(auto* mesh:{&cloth,other}) if(mesh)
        for(Vec3 p:mesh->positions) top=std::max(top,p.y);
    if(!std::isfinite(top)) return;
    const PosedSurface surface(body,top);
    for(auto* mesh:{&cloth,other}) if(mesh) {
        auto& points=mesh->positions;
        for(Vec3& p:points) p=surface.project(p);
        std::vector<bool> dirty(points.size(),true),next(points.size());
        // Vertices alone miss a skin triangle crossing the middle of a garment face.
        for(int pass=0;pass<16;++pass) {
            bool repaired=false;
            for(auto face:mesh->triangles) {
                if(!dirty[face[0]] && !dirty[face[1]] && !dirty[face[2]]) continue;
                const Vec3 push=surface.faceCorrection(points[face[0]],points[face[1]],points[face[2]]);
                if(dot(push,push)<=1e-12f) continue;
                for(int i:face) {
                    points[i]=surface.project(offset(points[i],push,1),true);
                    next[i]=true;
                }
                repaired=true;
            }
            if(!repaired) break;
            dirty.swap(next);
            std::fill(next.begin(),next.end(),false);
        }
    }
}

struct BodyContact::Data {
    Vec3 origin;
    float cell, invCell, waist;
    int nx,ny,nz;
    std::vector<float> distance;
    std::vector<float> instep;
    std::vector<Triangle> triangles;
    std::vector<Triangle> shoulderTriangles;
    std::vector<Section> sections;
    std::vector<std::array<BoundsXZ,4>> limbs;

    Data(const Mesh& body,const std::vector<std::array<float,2>>* weights,const Mesh* fittedSurface,float naturalWaist) {
        if(body.positions.empty()||body.triangles.empty()) throw std::invalid_argument("Empty fitting figure");
        if(weights && weights->size()!=body.positions.size()) throw std::invalid_argument("Invalid fitting figure weights");
        Vec3 lo=body.positions.front(),hi=lo;
        for(Vec3 v:body.positions) {
            lo={std::min(lo.x,v.x),std::min(lo.y,v.y),std::min(lo.z,v.z)};
            hi={std::max(hi.x,v.x),std::max(hi.y,v.y),std::max(hi.z,v.z)};
        }
        waist=naturalWaist>0?naturalWaist:mix(lo.y,hi.y,.61f);
        if(fittedSurface) for(auto f:fittedSurface->triangles) {
            const auto& p=fittedSurface->positions;
            const float y=(p[f[0]].y+p[f[1]].y+p[f[2]].y)/3;
            if(y>mix(lo.y,hi.y,.72f) && y<mix(lo.y,hi.y,.91f))
                shoulderTriangles.emplace_back(p[f[0]],p[f[1]],p[f[2]]);
        }
        cell=std::max({hi.x-lo.x,hi.y-lo.y,hi.z-lo.z,.01f})/192.f;
        invCell=1.f/cell;
        // An off-center lattice avoids ray coincidences at symmetric mesh vertices and poles.
        origin={lo.x-4.317f*cell,lo.y-4.583f*cell,lo.z-4.143f*cell};
        nx=int(std::ceil((hi.x-origin.x)*invCell))+6;
        ny=int(std::ceil((hi.y-origin.y)*invCell))+6;
        nz=int(std::ceil((hi.z-origin.z)*invCell))+6;
        distance.assign(size_t(nx)*ny*nz,std::numeric_limits<float>::max());
        instep.assign(nx*nz,0.f);
        std::vector<unsigned char> crossings(distance.size(),0);
        std::vector<std::vector<Vec3>> slices(ny);
        sections.resize(ny);
        limbs.resize(ny);
        triangles.reserve(body.triangles.size());
        for(auto f:body.triangles) {
            const Triangle t(body.positions.at(f[0]),body.positions.at(f[1]),body.positions.at(f[2]));
            if(dot(t.normal,t.normal)<.5f) continue;
            triangles.push_back(t);
            const int x0=int((std::min({t.a.x,t.b.x,t.c.x})-origin.x)*invCell);
            const int x1=int((std::max({t.a.x,t.b.x,t.c.x})-origin.x)*invCell);
            const int y0=int((std::min({t.a.y,t.b.y,t.c.y})-origin.y)*invCell);
            const int y1=int((std::max({t.a.y,t.b.y,t.c.y})-origin.y)*invCell);
            const int z0=int((std::min({t.a.z,t.b.z,t.c.z})-origin.z)*invCell);
            const int z1=int((std::max({t.a.z,t.b.z,t.c.z})-origin.z)*invCell);
            // A low cuff can rest on the instep. Rasterize the upper foot surface on the floor.
            const float ankle=lo.y+.073f*(hi.y-lo.y);
            if(t.normal.y>.01f && std::min({t.a.y,t.b.y,t.c.y})<ankle) {
                const float det=crossXZ(t.ab,sub(t.c,t.a));
                for(int z=z0;z<=z1+1;++z) for(int x=x0;x<=x1+1;++x) {
                    Vec3 q{origin.x+x*cell-t.a.x,0,origin.z+z*cell-t.a.z};
                    float u=crossXZ(q,sub(t.c,t.a))/det,v=crossXZ(t.ab,q)/det;
                    if(u<0 || v<0 || u+v>1) continue;
                    float h=t.a.y+u*t.ab.y-v*t.ca.y;
                    if(h<=ankle) instep[z*nx+x]=std::max(instep[z*nx+x],h);
                }
            }
            const bool arm=weights && ((*weights)[f[0]][0]+(*weights)[f[1]][0]+(*weights)[f[2]][0])>1.5f;
            const bool leg=weights && ((*weights)[f[0]][1]+(*weights)[f[1]][1]+(*weights)[f[2]][1])>1.5f;
            for(int iy=y0+1;iy<=y1;++iy) {
                float y=origin.y+iy*cell;
                const Vec3 corners[]={t.a,t.b,t.c};
                for(int i=0;i<3;++i) {
                    Vec3 a=corners[i],b=corners[(i+1)%3];
                    if((a.y<y)==(b.y<y)) continue;
                    Vec3 point=offset(a,sub(b,a),(y-a.y)/(b.y-a.y));
                    if(!arm) slices[iy].push_back(point);
                    if(arm || leg) limbs[iy][2*int(arm)+int(point.x>0)].include(point);
                }
            }
            // Signed crossings along Z distinguish arm/torso and inter-leg gaps.
            const double den=double(t.ab.x)*(-t.ca.y)-double(t.ab.y)*(-t.ca.x);
            if(std::abs(den)<1e-15) continue;
            for(int y=y0;y<=y1+1;++y) for(int x=x0;x<=x1+1;++x) {
                double px=double(origin.x)+x*double(cell)-t.a.x,py=double(origin.y)+y*double(cell)-t.a.y;
                double u=(px*(-t.ca.y)-py*(-t.ca.x))/den, v=(t.ab.x*py-t.ab.y*px)/den;
                if(u<0 || v<0 || u+v>1) continue;
                double hit=t.a.z+u*t.ab.z-v*t.ca.z;
                int z=int(std::ceil((hit-origin.z)/cell));
                crossings[(z*ny+y)*nx+x]^=1;
            }
        }
        rasterizeDistances();
        std::vector<Vec3> hull;
        for(int i=0;i<ny;++i) fitSection(sections[i],slices[i],hull);
        for(float& d:distance) d=std::sqrt(d);
        // Extend distances into the interior and empty space by two chamfer sweeps.
        const int plane=nx*ny;
        const auto sweep=[&](int dir) {
            int i=dir>0?0:int(distance.size())-1;
            for(int z=0;z<nz;++z) for(int y=0;y<ny;++y) {
                // At a boundary the cell itself plus a positive step cannot reduce its distance.
                int prevRow=i-(y?dir*nx:0),prevPlane=i-(z?dir*plane:0);
                float prev=std::numeric_limits<float>::infinity();
                for(int x=0;x<nx;++x) {
                    float d=std::fmin(distance[i],distance[prevRow]+cell);
                    d=std::fmin(d,distance[prevPlane]+cell);
                    distance[i]=prev=std::fmin(d,prev+cell);
                    i+=dir; prevRow+=dir; prevPlane+=dir;
                }
            }
        };
        sweep(1);
        sweep(-1);
        // Accumulate each Z ray's parity one contiguous plane at a time.
        for(int i=plane;i<int(crossings.size());++i) crossings[i]^=crossings[i-plane];
        for(size_t i=0;i<distance.size();++i) if(crossings[i]) distance[i]=-distance[i];
    }

    // Exact squared point-to-triangle distance at lattice samples adjacent to the skin. Each
    // worker owns a band of Y rows, so every cell takes the same minimum as a serial pass.
    void rasterizeDistances() {
        auto index=[&](float a,float b,float c,float o) {return int((std::min({a,b,c})-o)*invCell);};
        auto top=[&](float a,float b,float c,float o) {return int((std::max({a,b,c})-o)*invCell);};
        auto band=[&](int rowBegin,int rowEnd) {
            for(const Triangle& t:triangles) {
                const int y0=std::max(index(t.a.y,t.b.y,t.c.y,origin.y)-1,rowBegin);
                const int y1=std::min(top(t.a.y,t.b.y,t.c.y,origin.y)+2,rowEnd-1);
                if(y0>y1) continue;
                const int x0=index(t.a.x,t.b.x,t.c.x,origin.x),x1=top(t.a.x,t.b.x,t.c.x,origin.x);
                const int z0=index(t.a.z,t.b.z,t.c.z,origin.z),z1=top(t.a.z,t.b.z,t.c.z,origin.z);
                for(int z=z0-1;z<=z1+2;++z) for(int y=y0;y<=y1;++y) {
                    float* row=&distance[(z*ny+y)*nx];
                    Vec3 p{0,origin.y+y*cell,origin.z+z*cell};
                    for(int x=x0-1;x<=x1+2;++x) {
                        p.x=origin.x+x*cell;
                        row[x]=std::min(row[x],t.squaredDistance(p));
                    }
                }
            }
        };
        const int workers=int(std::clamp(std::thread::hardware_concurrency(),1u,8u));
        std::vector<std::thread> pool;
        for(int w=1;w<workers;++w) pool.emplace_back(band,ny*w/workers,ny*(w+1)/workers);
        band(0,ny/workers);
        for(auto& thread:pool) thread.join();
    }

    float sample(Vec3 p,Vec3* gradient=nullptr,float threshold=0) const {
        Vec3 q{(p.x-origin.x)*invCell,(p.y-origin.y)*invCell,(p.z-origin.z)*invCell};
        if(q.x<0||q.y<0||q.z<0||q.x>=nx-1||q.y>=ny-1||q.z>=nz-1)
            return std::numeric_limits<float>::infinity();
        int x=int(q.x),y=int(q.y),z=int(q.z);
        float u=q.x-x,v=q.y-y,w=q.z-z;
        const float* a=&distance[(z*ny+y)*nx+x];
        const float* b=a+nx*ny;
        float a0=mix(a[0],a[1],u),a1=mix(a[nx],a[nx+1],u);
        float b0=mix(b[0],b[1],u),b1=mix(b[nx],b[nx+1],u);
        float front=mix(a0,a1,v),back=mix(b0,b1,v);
        const float d=mix(front,back,w);
        if(gradient && !(d>=threshold)) {
            *gradient={invCell*mix(mix(a[1]-a[0],a[nx+1]-a[nx],v),mix(b[1]-b[0],b[nx+1]-b[nx],v),w),
                       invCell*mix(a1-a0,b1-b0,w),invCell*(back-front)};
        }
        return d;
    }
};

BodyContact::BodyContact(const Mesh& body,const std::vector<std::array<float,2>>* weights,const Mesh* fittedSurface,
                         float naturalWaist)
    : data(std::make_shared<Data>(body,weights,fittedSurface,naturalWaist)) {}

float BodyContact::waistHeight() const { return data->waist; }

Vec3 BodyContact::limbCenter(float y,int side,bool arm,Vec3 fallback) const {
    const float row=(y-data->origin.y)*data->invCell;
    if(row<0 || row>=data->ny-1) return fallback;
    const int i=int(row), limb=2*int(arm)+int(side>0);
    Vec3 a=data->limbs[i][limb].center(fallback), b=data->limbs[i+1][limb].center(fallback);
    return {mix(a.x,b.x,row-i),y,mix(a.z,b.z,row-i)};
}

float BodyContact::armGirth(float y,int side) const {
    const int row=std::clamp(int(std::lround((y-data->origin.y)*data->invCell)),0,data->ny-1);
    const auto& arm=data->limbs[row][2+int(side>0)];
    if(arm.minX>=arm.maxX || arm.minZ>=arm.maxZ) return 0;
    const float a=.433f*(arm.maxX-arm.minX),b=.5f*(arm.maxZ-arm.minZ);
    return .5f*tau*(3*(a+b)-std::sqrt((3*a+b)*(a+3*b)));
}

float BodyContact::floorHeight(Vec3 p) const {
    float u=(p.x-data->origin.x)*data->invCell,v=(p.z-data->origin.z)*data->invCell;
    if(u<0 || v<0 || u>=data->nx-1 || v>=data->nz-1) return 0;
    int x=int(u),z=int(v);
    const float* h=&data->instep[z*data->nx+x];
    return mix(mix(h[0],h[1],u-x),mix(h[data->nx],h[data->nx+1],u-x),v-z);
}

Vec3 BodyContact::dress(Vec3 p,float clearance,float armGap,bool snug) const {
    float y=(p.y-data->origin.y)*data->invCell;
    if(y<0 || y>=data->ny-1) return p;
    int row=int(y);
    const auto &a=data->sections[row],&b=data->sections[row+1];
    if(a.radii[0]<=0 || b.radii[0]<=0) return p;
    Vec3 center{mix(a.center.x,b.center.x,y-row),p.y,mix(a.center.z,b.center.z,y-row)};
    Vec3 ray=sub(p,center);
    float r=std::hypot(ray.x,ray.z);
    if(r<1e-7f) ray={0,0,1}; else {ray.x/=r;ray.z/=r;}
    float angle=std::atan2(ray.z,ray.x)*(radialSteps/tau);
    if(angle<0) angle+=radialSteps;
    int i=int(angle)%radialSteps,next=(i+1)%radialSteps;
    auto radius=[&](const Section& s){return mix(s.radii[i],s.radii[next],angle-std::floor(angle));};
    float skin=mix(radius(a),radius(b),y-row);
    // Use the actual gap between the arm and the torso when threading each side panel.
    if(std::abs(ray.x)>.25f) {
        const int arm=2+int(ray.x>0);
        const auto& lower=data->limbs[row][arm];
        const auto& upper=data->limbs[row+1][arm];
        if(lower.minX<=lower.maxX && upper.minX<=upper.maxX) {
            const float t=y-row;
            const float inner=ray.x>0?mix(lower.minX,upper.minX,t):mix(lower.maxX,upper.maxX,t);
            const float radius=(inner-center.x-std::copysign(armGap,ray.x))/ray.x, z=center.z+radius*ray.z;
            const float gap=std::max(mix(lower.minZ,upper.minZ,t)-z,z-mix(lower.maxZ,upper.maxZ,t));
            const float weight=std::clamp((.024f+armGap-gap)/.018f,0.f,1.f);
            if(radius>0) r=mix(r,std::min(r,radius-2*clearance),weight*weight*(3-2*weight));
        }
    }
    return offset(center,ray,snug?skin+clearance:std::max(r,skin+clearance));
}

Vec3 BodyContact::project(Vec3 point,float clearance) const {
    // Newton projection on the trilinear field also handles deep intersections after a body edit.
    const float threshold=clearance-.000005f;
    for(int pass=0;pass<5;++pass) {
        Vec3 n{};
        float d=data->sample(point,&n,threshold);
        if(d>=threshold) return point;
        float n2=dot(n,n);
        if(n2<.025f) {n={0,0,1};n2=1;}
        point=offset(point,n,(clearance-d)/std::max(n2,.5f));
    }
    // Opposing surfaces in a narrow armpit can leave no feasible offset between them.
    // Escape the medial ridge along the first axis with space for the cloth thickness.
    constexpr Vec3 axes[]={{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
    for(float span=0;;span+=data->cell) {
        for(Vec3 direction:axes) {
            if(data->sample(offset(point,direction,span))<clearance) continue;
            float lo=std::max(0.f,span-data->cell),hi=span;
            for(int i=0;i<7;++i) {
                float mid=.5f*(lo+hi);
                if(data->sample(offset(point,direction,mid))<clearance) lo=mid;
                else hi=mid;
            }
            return offset(point,direction,hi);
        }
    }
}

float BodyContact::panelDepth(Vec3 point,float direction,float clearance) const {
    for(int i=0;i<32;++i) {
        const float distance=data->sample(point);
        if(distance>=clearance) break;
        point.z+=direction*std::clamp(clearance-distance,.002f,.025f);
    }
    return point.z;
}

float BodyContact::shoulderHeight(float x,float z,float upperY,float fallbackY) const {
    float best=-std::numeric_limits<float>::infinity();
    const auto& surface=data->shoulderTriangles.empty()?data->triangles:data->shoulderTriangles;
    for(const auto& t:surface) {
        if(t.normal.y<=.0001f || x<std::min({t.a.x,t.b.x,t.c.x}) || x>std::max({t.a.x,t.b.x,t.c.x}) ||
           z<std::min({t.a.z,t.b.z,t.c.z}) || z>std::max({t.a.z,t.b.z,t.c.z})) continue;
        double den=double(t.ab.x)*(-t.ca.z)-double(t.ab.z)*(-t.ca.x);
        if(std::abs(den)<1e-15) continue;
        double px=x-t.a.x,pz=z-t.a.z;
        double u=(px*(-t.ca.z)-pz*(-t.ca.x))/den,v=(t.ab.x*pz-t.ab.z*px)/den;
        if(u<0||v<0||u+v>1) continue;
        float y=float(t.a.y+u*t.ab.y-v*t.ca.y);
        if(y<=upperY) best=std::max(best,y);
    }
    return std::isfinite(best)?best:fallbackY;
}

float BodyContact::minVertexDistance(const Mesh& cloth) const {
    float limit=std::numeric_limits<float>::infinity();
    for(Vec3 p:cloth.positions) for(const auto& t:data->triangles) {
        if(p.y-limit>std::max({t.a.y,t.b.y,t.c.y}) || p.y+limit<std::min({t.a.y,t.b.y,t.c.y}) ||
           p.x-limit>std::max({t.a.x,t.b.x,t.c.x}) || p.x+limit<std::min({t.a.x,t.b.x,t.c.x}) ||
           p.z-limit>std::max({t.a.z,t.b.z,t.c.z}) || p.z+limit<std::min({t.a.z,t.b.z,t.c.z})) continue;
        const float d=std::sqrt(t.squaredDistance(p));
        limit=std::min(limit,d);
    }
    return limit;
}
}
