#include "avatar.hpp"
#include "cloth_math.hpp"
#include "measurements.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <limits>

namespace closet {
namespace {
struct Position { std::int16_t x,y,z; };
struct Sample {
    std::int16_t x,y,z;
    std::uint8_t arm,leg;
};
constexpr Sample female[]={
#include "../../assets/studio-female-vertices.inc"
};
constexpr Sample male[]={
#include "../../assets/studio-male-vertices.inc"
};
constexpr std::array<int,3> femaleFaces[]={
#include "../../assets/studio-female-triangles.inc"
};
constexpr std::array<int,3> maleFaces[]={
#include "../../assets/studio-male-triangles.inc"
};
constexpr Position femaleEyes[]={
#include "../../assets/studio-female-eyes.inc"
};
constexpr Position maleEyes[]={
#include "../../assets/studio-male-eyes.inc"
};
constexpr std::array<int,3> femaleEyeFaces[]={
#include "../../assets/studio-female-eye-triangles.inc"
};
constexpr std::array<int,3> maleEyeFaces[]={
#include "../../assets/studio-male-eye-triangles.inc"
};
constexpr float packedUnit=.0001f;
constexpr float authoredHeight=1.70f;
constexpr float legPivotZ=.012f;

// Monotone Hermite interpolation gives adjacent tape sections a shared slope.
struct GirthProfile {
    std::array<float,5> level, scale, slope{};

    GirthProfile(float chestLevel,float hip,float waist,float chest)
        : level{.27f,hipTapeLevel,waistTapeLevel,chestLevel,shoulderTapeLevel},
          scale{1.f,hip,waist,chest,1.f} {
        for(size_t i=1;i+1<level.size();++i) {
            const float lower=level[i]-level[i-1],upper=level[i+1]-level[i];
            const float a=(scale[i]-scale[i-1])/lower,b=(scale[i+1]-scale[i])/upper;
            if(a*b>0) {
                const float wa=2*upper+lower,wb=upper+2*lower;
                slope[i]=(wa+wb)/(wa/a+wb/b);
            }
        }
    }

    float at(float h) const {
        if(h<=level.front() || h>=level.back()) return 1.f;
        const size_t i=std::upper_bound(level.begin(),level.end(),h)-level.begin()-1;
        const float range=level[i+1]-level[i],t=(h-level[i])/range;
        const float s=1-t;
        return s*s*((1+2*t)*scale[i]+t*range*slope[i])
               +t*t*((3-2*t)*scale[i+1]-s*range*slope[i+1]);
    }
};

template <size_t vertices, size_t faces>
AvatarRest unpack(const Sample (&samples)[vertices], const std::array<int,3> (&triangles)[faces]) {
    AvatarRest rest;
    rest.mesh.positions.reserve(vertices);
    rest.limbWeights.reserve(vertices);
    for(auto v:samples) {
        rest.mesh.positions.push_back({v.x*packedUnit,v.y*packedUnit,v.z*packedUnit});
        rest.limbWeights.push_back({v.arm/255.f,v.leg/255.f});
    }
    rest.mesh.triangles.assign(std::begin(triangles),std::end(triangles));
    return rest;
}
}

ArmRotation::ArmRotation(Body body,float degrees)
    : pivotX(body.shoulder*.004f),pivotY(body.height*.00825f),
      sine(std::sin(degrees*cloth_math::pi/180.f)),cosine(std::cos(degrees*cloth_math::pi/180.f)) {}

Vec3 ArmRotation::apply(Vec3 p,int side) const {
    const float x=side*p.x-pivotX,y=p.y-pivotY;
    return {side*(pivotX+cosine*x-sine*y),pivotY+sine*x+cosine*y,p.z};
}

Vec3 ArmRotation::blend(Vec3 p,float weight) const {
    using namespace cloth_math;
    return weight==0?p:p+(apply(p,p.x<0?-1:1)-p)*weight;
}

LegSwing::LegSwing(Body body,float degrees)
    : pivotY(body.height*.00505f),
      cosineDelta(std::cos(degrees*cloth_math::pi/180.f)-1.f),
      sine(std::sin(degrees*cloth_math::pi/180.f)) {}

float LegSwing::influence(float x,float legWeight) {
    // Skin and fabric bridge the two hips at the centerline.
    return legWeight*(2.f*cloth_math::smoothBetween(-.045f,.045f,x)-1.f);
}

Vec3 LegSwing::apply(Vec3 p,float influence) const {
    if(influence==0 || sine==0) return p;
    const float a=1.f+std::abs(influence)*cosineDelta,b=influence*sine;
    const float y=p.y-pivotY,z=p.z-legPivotZ;
    return {p.x,pivotY+a*y-b*z,legPivotZ+b*y+a*z};
}

Vec3 LegSwing::inverse(Vec3 p,float influence) const {
    if(influence==0 || sine==0) return p;
    const float a=1.f+std::abs(influence)*cosineDelta,b=influence*sine;
    const float y=p.y-pivotY,z=p.z-legPivotZ,scale=1.f/(a*a+b*b);
    return {p.x,pivotY+(a*y+b*z)*scale,legPivotZ+(a*z-b*y)*scale};
}

float fittedHeightAt(float y,float sourceHeight,float targetHeight) {
    const float h=y/sourceHeight;
    const float head=cloth_math::smoothBetween(.835f,.90f,h);
    return y+(targetHeight-sourceHeight)*cloth_math::blend(h,1.f,head);
}

const AvatarRest& avatarRest(bool masculine) {
    if(masculine){static const auto model=unpack(male,maleFaces); return model;}
    static const auto model=unpack(female,femaleFaces);
    return model;
}

Mesh bodyMesh(Body body,bool masculine) {
    using namespace cloth_math;
    const auto& rest=avatarRest(masculine);
    static const auto femaleMeasurements=measureBody(avatarRest(false).mesh,false);
    static const auto maleMeasurements=measureBody(avatarRest(true).mesh,true);
    const auto& source=masculine?maleMeasurements:femaleMeasurements;
    const float stature=body.height/(100*(source.crown-source.sole));
    float hips=body.hips/source.hips.cm;
    float waist=body.waist/source.waist.cm;
    float chest=body.chest/source.chest.cm;
    float shoulder=(body.shoulder-source.shoulderWidthCm)*.005f;
    Mesh mesh=rest.mesh;
    for(int iteration=0;iteration<8;++iteration) {
        const GirthProfile width(chestTapeLevel(masculine),hips,std::pow(waist,.87f),std::pow(chest,1.08f));
        const GirthProfile depth(chestTapeLevel(masculine),hips,std::pow(waist,1.13f),std::pow(chest,.92f));
        for(size_t i=0;i<mesh.positions.size();++i) {
            Vec3 p=rest.mesh.positions[i];
            const float restHeight=p.y;
            p.y=fittedHeightAt(restHeight,source.crown-source.sole,body.height*.01f);
            const float h=restHeight/(source.crown-source.sole);
            const float arm=rest.limbWeights[i][0];
            const float collar=smoothBetween(.716f,shoulderTapeLevel,h)*(1-smoothBetween(.833f,.898f,h));
            const float upper=collar*smoothBetween(.027f,.197f,std::abs(p.x));
            p.x=p.x*blend(width.at(h),1.f,arm)+std::copysign(1.f,p.x)*shoulder*blend(upper,1.f,arm);
            p.z*=blend(depth.at(h),1.f,arm);
            if(!masculine) {
                // Move the whole hand, blending the shortening into the forearm above the wrist.
                const float forearm=arm*(1-smoothBetween(.90f,1.14f,restHeight));
                p.x-=std::copysign(.010f*forearm,p.x);
                p.y+=.022f*stature*forearm;
                p.z-=.004f*forearm;
            }
            mesh.positions[i]=p;
        }
        const auto fitted=measureBody(mesh,masculine);
        if(std::abs(fitted.chest.cm-body.chest)<.15f && std::abs(fitted.waist.cm-body.waist)<.15f &&
           std::abs(fitted.hips.cm-body.hips)<.15f && std::abs(fitted.shoulderWidthCm-body.shoulder)<.15f) break;
        hips*=body.hips/fitted.hips.cm;
        waist*=body.waist/fitted.waist.cm;
        chest*=body.chest/fitted.chest.cm;
        shoulder+=(body.shoulder-fitted.shoulderWidthCm)*.005f;
    }
    if(body.armAngle!=0) {
        const ArmRotation pose(body,body.armAngle);
        for(size_t i=0;i<mesh.positions.size();++i)
            mesh.positions[i]=pose.blend(mesh.positions[i],rest.limbWeights[i][0]);
    }
    return mesh;
}

Mesh displayBodyMesh(const Mesh& skin,bool masculine,float heightCm) {
    const auto* eyes=masculine?maleEyes:femaleEyes;
    const size_t eyeCount=masculine?std::size(maleEyes):std::size(femaleEyes);
    const auto* faces=masculine?maleEyeFaces:femaleEyeFaces;
    const size_t faceCount=masculine?std::size(maleEyeFaces):std::size(femaleEyeFaces);
    Mesh display=skin;
    const int offset=int(display.positions.size());
    display.positions.reserve(display.positions.size()+eyeCount);
    display.triangles.reserve(display.triangles.size()+faceCount);
    for(size_t i=0;i<eyeCount;++i)
        display.positions.push_back({eyes[i].x*packedUnit,
                                     fittedHeightAt(eyes[i].y*packedUnit,authoredHeight,heightCm*.01f),
                                     eyes[i].z*packedUnit});
    for(size_t i=0;i<faceCount;++i) display.triangles.push_back({faces[i][0]+offset,faces[i][1]+offset,faces[i][2]+offset});
    return display;
}

Hair displayHair(const Mesh& skin,bool masculine) {
    using namespace cloth_math;
    Hair hair;
    if(skin.positions.empty()) return hair;
    float top=skin.positions.front().y;
    for(Vec3 p:skin.positions) top=std::max(top,p.y);
    float front=-1.f,back=1.f;
    for(Vec3 p:skin.positions) if(std::abs(p.y-(top-.08f))<.01f) {front=std::max(front,p.z); back=std::min(back,p.z);}
    const Vec3 centre{0,top-.10f,.5f*(front+back)};

    // A ray from the head's vertical axis stays in the half-plane of its azimuth, so the
    // head triangles are binned by the azimuth range they cover.
    constexpr int bins=48;
    auto azimuth=[&](Vec3 p){ return std::atan2(p.x,p.z-centre.z); };
    auto binOf=[&](float a){ return std::clamp(int((a+pi)/(2*pi)*bins),0,bins-1); };
    std::vector<std::array<Vec3,3>> head;
    std::array<std::vector<int>,bins> binned;
    for(const auto& f:skin.triangles) {
        const Vec3 a=skin.positions[f[0]],b=skin.positions[f[1]],c=skin.positions[f[2]];
        if(std::min({a.y,b.y,c.y})<top-.27f || std::max({std::abs(a.x),std::abs(b.x),std::abs(c.x)})>.14f) continue;
        std::array<float,3> angle{azimuth(a),azimuth(b),azimuth(c)};
        std::sort(angle.begin(),angle.end());
        const int index=int(head.size());
        head.push_back({a,b,c});
        // The covered arc is the circle minus its largest gap between vertex azimuths.
        const float gaps[]={angle[1]-angle[0],angle[2]-angle[1],angle[0]+2*pi-angle[2]};
        const int widest=int(std::max_element(std::begin(gaps),std::end(gaps))-std::begin(gaps));
        if(gaps[widest]<pi) { for(auto& bin:binned) bin.push_back(index); continue; }
        const float from=angle[(widest+1)%3];
        const float span=2*pi-gaps[widest];
        const int first=binOf(from)-1,count=int(span/(2*pi)*bins)+3;
        for(int k=0;k<count;++k) binned[((first+k)%bins+bins)%bins].push_back(index);
    }
    // Farthest crossing, so the shell clears the outer surface even where the origin is outside.
    auto reach=[&](Vec3 origin,Vec3 d,float a){
        float best=-1.f;
        for(int index:binned[binOf(a)]) {
            const auto& t=head[index];
            const Vec3 e1=t[1]-t[0],e2=t[2]-t[0],h=cross(d,e2);
            const float det=dot(e1,h);
            if(std::abs(det)<1e-12f) continue;
            const Vec3 s=origin-t[0];
            const float u=dot(s,h)/det;
            if(u<0 || u>1) continue;
            const Vec3 q=cross(s,e1);
            const float v=dot(d,q)/det;
            if(v<0 || u+v>1) continue;
            best=std::max(best,dot(e2,q)/det);
        }
        return best;
    };

    // Each column runs from the crown down the head: s up to pi/2 sweeps the dome by elevation,
    // and beyond that the strands drop vertically at `drop` metres per unit of s.
    constexpr int columns=96,rows=44;
    constexpr float drop=.09f,ear=pi*.5f;
    auto endOf=[&](float a){
        const float side=std::abs(a);
        // A soft widow's peak: the hairline rises toward the temples before it sweeps down.
        const float hairline=1.02f-.12f*smoothBetween(.15f,.65f,side);
        if(!masculine) {
            const float length=ear+(.105f+.018f*(1-smoothBetween(1.4f,2.6f,side)))/drop;
            return blend(hairline,length,smoothBetween(.72f,1.28f,side));
        }
        const float temple=blend(hairline,ear-.12f,smoothBetween(.75f,1.30f,side));
        return blend(temple,ear+.05f/drop,smoothBetween(1.85f,2.85f,side));
    };
    struct Sample { Vec3 origin,direction; float s,radius; };
    std::vector<Sample> grid(columns*(rows+1));
    for(int i=0;i<columns;++i) {
        const float a=-pi+2*pi*i/columns,end=endOf(a);
        const Vec3 level{std::sin(a),0,std::cos(a)};
        for(int j=0;j<=rows;++j) {
            const float s=end*std::min(j,rows-1)/(rows-1);
            Sample& g=grid[i*(rows+1)+j];
            g.s=s;
            if(s<=ear) {
                const float e=ear-s;
                g.origin=centre;
                g.direction=level*std::cos(e)+Vec3{0,std::sin(e),0};
            } else {
                g.origin={0,centre.y-(s-ear)*drop,centre.z};
                g.direction=level;
            }
            g.radius=reach(g.origin,g.direction,a);
        }
    }
    for(int i=0;i<columns;++i) for(int j=0;j<=rows;++j) {
        float& r=grid[i*(rows+1)+j].radius;
        if(r<0) r=j?grid[i*(rows+1)+j-1].radius:.10f;
        if(r<0) r=.10f;
    }
    // Spread the shell over small bumps such as the ears, never pulling it inside the skin.
    std::vector<float> outer(grid.size());
    for(size_t k=0;k<grid.size();++k) outer[k]=grid[k].radius;
    for(int pass=0;pass<3;++pass) {
        std::vector<float> next=outer;
        for(int i=0;i<columns;++i) for(int j=1;j<rows;++j) {
            float sum=0;
            for(int di=-1;di<=1;++di) for(int dj=-1;dj<=1;++dj)
                sum+=outer[((i+di+columns)%columns)*(rows+1)+j+dj];
            next[i*(rows+1)+j]=std::max(grid[i*(rows+1)+j].radius,sum/9);
        }
        outer=next;
    }
    // Hanging hair falls straight from the widest point of the head, ears included. Neighbouring
    // columns share that width so the curtain has no vertical creases.
    std::vector<float> widest(columns,0.f);
    if(!masculine) {
        for(int i=0;i<columns;++i) for(int j=0;j<rows;++j) {
            const Sample& g=grid[i*(rows+1)+j];
            if(g.s>ear-.6f) widest[i]=std::max(widest[i],outer[i*(rows+1)+j]*std::sqrt(1-g.direction.y*g.direction.y));
        }
        for(int pass=0;pass<6;++pass) {
            std::vector<float> next(columns);
            for(int i=0;i<columns;++i)
                next[i]=std::max(widest[i],.25f*widest[(i+columns-1)%columns]+.5f*widest[i]+.25f*widest[(i+1)%columns]);
            widest=next;
        }
    }
    hair.mesh.positions.reserve(grid.size());
    hair.strand.reserve(grid.size());
    for(int i=0;i<columns;++i) {
        const float a=-pi+2*pi*i/columns,end=endOf(a);
        for(int j=0;j<=rows;++j) {
            const Sample& g=grid[i*(rows+1)+j];
            float r=outer[i*(rows+1)+j];
            if(!masculine) {
                const float flat=std::sqrt(1-g.direction.y*g.direction.y);
                // An elliptical crown flares out to the hanging width instead of stepping at ear level.
                const float rise=g.direction.y/.94f;
                const float reach=widest[i]*std::sqrt(std::max(0.f,1-rise*rise));
                if(flat>1e-3f) r=std::max(r,reach/flat);
            }
            float thickness;
            if(masculine) thickness=blend(.013f,.003f,smoothBetween(.5f,end,g.s));
            else {
                const float face=1-smoothBetween(1.15f,1.9f,std::abs(a));
                thickness=(.012f+.006f*smoothBetween(ear-.3f,ear+.4f,g.s))*
                          blend(1.f,.25f,face*smoothBetween(end-.35f,end,g.s));
            }
            // The ends of a bob curl slightly under toward the neck.
            if(!masculine && g.s>ear) r*=1-.06f*smoothBetween(end-.3f,end,g.s);
            // The last ring closes the shell back onto the skin.
            if(j==rows) { r=grid[i*(rows+1)+j].radius; thickness=.001f; }
            hair.mesh.positions.push_back(g.origin+g.direction*(r+thickness));
            hair.strand.push_back({a,g.s,0});
        }
    }
    for(int i=0;i<columns;++i) {
        const int n=(i+1)%columns;
        for(int j=0;j<rows;++j) {
            const int a=i*(rows+1)+j,b=n*(rows+1)+j;
            if(j>0) hair.mesh.triangles.push_back({a,b,a+1});
            hair.mesh.triangles.push_back({b,b+1,a+1});
        }
    }
    return hair;
}

BodyContact fittingContact(const Mesh& skin,bool masculine) {
    const auto measured=measureBody(skin,masculine);
    return BodyContact(skin,&avatarRest(masculine).limbWeights,&skin,measured.waist.y);
}
} // namespace closet

namespace closet {
namespace {
constexpr float kneeBlend=.065f;
}
// Rotation about the x axis through the pivot: positive angles carry a hanging limb forward (+z).
Vec3 Walk::Rotation::apply(Vec3 p,Vec3 pivot,bool inverse) const {
    const float dy=p.y-pivot.y,dz=p.z-pivot.z,s=inverse ? -sine : sine;
    return {p.x,pivot.y+dy*cosine+dz*s,pivot.z+dz*cosine-dy*s};
}

WalkRig walkRig(const Mesh& skin,bool masculine) {
    using namespace cloth_math;
    const auto& weights=avatarRest(masculine).limbWeights;
    const size_t n=std::min(weights.size(),skin.positions.size());
    WalkRig rig;
    if(n==0) return rig;
    float bottom=skin.positions[0].y,top=bottom;
    for(size_t i=0;i<n;++i) {bottom=std::min(bottom,skin.positions[i].y); top=std::max(top,skin.positions[i].y);}
    const float height=top-bottom,kneeY=bottom+.285f*height;
    std::array<Vec3,2> shoulder{},hip{},knee{};
    std::array<int,2> shoulders{},hips{},knees{};
    float crotch=std::numeric_limits<float>::infinity();
    for(size_t i=0;i<n;++i) {
        const Vec3 p=skin.positions[i];
        const auto w=weights[i];
        const int s=p.x>0;
        // Joints sit at the centres of the rings where the skin hands over from torso to limb.
        if(w[0]>.35f && w[0]<.65f) {shoulder[s]=shoulder[s]+p; ++shoulders[s];}
        if(w[1]>.35f && w[1]<.65f) {hip[s]=hip[s]+p; ++hips[s];}
        if(w[1]>.95f && std::abs(p.y-kneeY)<.015f) {knee[s]=knee[s]+p; ++knees[s];}
        if(w[0]<.5f && w[1]<.5f && std::abs(p.x)<.03f && p.y<bottom+.6f*height) crotch=std::min(crotch,p.y);
    }
    rig.crotch=std::isfinite(crotch)?crotch:bottom+.47f*height;
    for(int s=0;s<2;++s) {
        const float side=s?1.f:-1.f;
        rig.shoulder[s]=shoulders[s]?shoulder[s]*(1.f/shoulders[s]):Vec3{side*.18f,bottom+.82f*height,0};
        rig.hip[s]=hips[s]?hip[s]*(1.f/hips[s]):Vec3{side*.09f,bottom+.50f*height,0};
        rig.hip[s].y=std::max(rig.hip[s].y,rig.crotch+.04f);
        rig.knee[s]=knees[s]?knee[s]*(1.f/knees[s]):Vec3{side*.09f,kneeY,0};
    }
    // Per height and side: the widest torso point and the innermost arm point.
    rig.binLow=bottom;
    const int bins=int(height/rig.binSize)+2;
    std::vector<std::array<std::array<float,2>,2>> extent(bins,{{{0.f,1e9f},{0.f,1e9f}}});
    for(size_t i=0;i<n;++i) {
        const Vec3 p=skin.positions[i];
        auto& e=extent[std::clamp(int((p.y-bottom)/rig.binSize),0,bins-1)][p.x>0];
        if(weights[i][0]<.5f) e[0]=std::max(e[0],std::abs(p.x));
        else e[1]=std::min(e[1],std::abs(p.x));
    }
    rig.armSplit.resize(bins);
    for(int b=0;b<bins;++b) for(int s=0;s<2;++s) {
        const float torso=extent[b][s][0],arm=extent[b][s][1];
        auto& split=rig.armSplit[b][s];
        if(arm>=1e9f) continue;
        if(arm>torso) {split.at=.5f*(arm+torso); split.width=std::clamp(.5f*(arm-torso),.002f,.01f);}
        else {split.at=std::abs(rig.shoulder[s].x); split.width=.015f;} // narrow, so the side torso stays put under a swinging arm
    }
    return rig;
}

Walk Walk::at(std::shared_ptr<const WalkRig> rig,float phase,float amount) {
    Walk walk;
    walk.rig=std::move(rig);
    walk.amount=cloth_math::smoothBetween(0,1,amount);
    if(!walk.active()) return walk;
    auto rotation=[](float angle) -> Rotation { return {std::cos(angle),std::sin(angle)}; };
    for(int s=0;s<2;++s) {
        const float a=phase+s*cloth_math::pi;
        walk.leg[s]=rotation(walk.amount*(.06f+.26f*std::sin(a)));
        // The knee folds while its leg swings forward and gives a little under load after heel strike.
        walk.knee[s]=rotation(walk.amount*(.06f+.80f*std::pow(std::max(0.f,std::cos(a)),2.f)
                                           +.14f*std::pow(std::max(0.f,-std::cos(a)),3.f)));
        // Arms swing opposite the same-side leg, a little further forward than back, as people's do.
        walk.arm[s]=rotation(walk.amount*(.04f-.30f*std::sin(a)));
    }
    return walk;
}

std::array<float,2> Walk::weight(Vec3 p) const {
    if(!rig) return {0,0};
    const int s=p.x>0;
    float arm=0;
    const int bin=int(std::floor((p.y-rig->binLow)/rig->binSize));
    if(bin>=0 && bin<int(rig->armSplit.size())) {
        const auto split=rig->armSplit[bin][s];
        if(split.at<1e8f) arm=cloth_math::smoothBetween(split.at-split.width,split.at+split.width,std::abs(p.x));
    }
    return {arm,(1-arm)*cloth_math::smoothBetween(rig->crotch+.03f,rig->crotch-.04f,p.y)};
}

Vec3 Walk::pose(Vec3 p,std::array<float,2> w,int side) const {
    using namespace cloth_math;
    if(!active()) return p;
    const int s=side>=0?side:p.x>0;
    if(w[1]>0) {
        const float shin=w[1]*smoothBetween(rig->knee[s].y+kneeBlend,rig->knee[s].y-kneeBlend,p.y);
        p=p+(knee[s].apply(p,rig->knee[s],true)-p)*shin;
        p=p+(leg[s].apply(p,rig->hip[s])-p)*w[1];
    }
    if(w[0]>0) p=p+(arm[s].apply(p,rig->shoulder[s])-p)*w[0];
    return p;
}

Vec3 Walk::unpose(Vec3 p,std::array<float,2> w,int side) const {
    using namespace cloth_math;
    if(!active()) return p;
    const int s=side>=0?side:p.x>0;
    if(w[0]>0) p=p+(arm[s].apply(p,rig->shoulder[s],true)-p)*w[0];
    if(w[1]>0) {
        p=p+(leg[s].apply(p,rig->hip[s],true)-p)*w[1];
        const Vec3 pivot=rig->knee[s];
        if(p.y>=pivot.y+kneeBlend) return p;
        const float dy=p.y-pivot.y,dz=p.z-pivot.z;
        auto unbend=[&](float weight) {
            const float a=blend(1.f,knee[s].cosine,weight),b=weight*knee[s].sine;
            const float inverse=1.f/(a*a+b*b);
            return Vec3{p.x,pivot.y+(a*dy+b*dz)*inverse,pivot.z+(a*dz-b*dy)*inverse};
        };
        Vec3 rest=unbend(w[1]);
        if(rest.y<=pivot.y-kneeBlend) return rest;
        // The bend weight comes from the unposed height, which on the calf can be much lower.
        float low=0,high=w[1];
        for(int i=0;i<8;++i) {
            const float weight=.5f*(low+high);
            rest=unbend(weight);
            if(w[1]*smoothBetween(pivot.y+kneeBlend,pivot.y-kneeBlend,rest.y)>weight) low=weight;
            else high=weight;
        }
        p=rest;
    }
    return p;
}
}
