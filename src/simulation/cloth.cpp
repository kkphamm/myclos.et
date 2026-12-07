#include "avatar.hpp"
#include "catalog.hpp"
#include "cloth_math.hpp"
#include <algorithm>
#include <cstdint>
#include <limits>
#include <numeric>
#include <stdexcept>

namespace closet {
using namespace cloth_math;
namespace {
// Leave room for the skin between sampled points on a cloth edge or face.
constexpr float surfaceGap=clearance+.0023f;

// Smooth 1D value noise in [0,1] from hashed integer knots.
float valueNoise(double t) {
    auto knot=[](std::int64_t i) {
        std::uint32_t h=std::uint32_t(i)*747796405u+2891336453u;
        h=((h>>((h>>28)+4))^h)*277803737u;
        return float((h>>22)^h)/4294967295.f;
    };
    const double cell=std::floor(t);
    const auto i=std::int64_t(cell);
    float f=float(t-cell); f=f*f*(3-2*f);
    return knot(i)+(knot(i+1)-knot(i))*f;
}
}

Gust windGust(double t,float strength,float direction) {
    // Slow swells, squared so strong gusts are rarer, plus a little flutter. Mean stays near 1x.
    const float swell=valueNoise(.6*t), flutter=valueNoise(2.3*t+17)-.5f;
    const float scale=.75f+.9f*swell*swell+.15f*flutter;
    // Let the heading wander by up to about 9 degrees either side.
    return {strength*scale,direction+.32f*(valueNoise(.35*t+53)-.5f)};
}

Vec3 Simulation::projectRest(Vec3 p,float gap) const {
    const auto& design=*garment;
    if(design.cut==Cut::Sweatshirt) {
        // Pad the shoulder cap without closing the gap between the upper arm and torso.
        gap+=.006f*smoothBetween(.74f,.80f,p.y/(.01f*body.height));
    }
    if(design.pants() && p.y<.15f) {
        const float ankle=design.cut==Cut::Joggers?.00032f*body.height:0.f;
        // Loose cuffs settle on the floor when standing. The instep supports them during a stride.
        const bool onInstep=design.cut==Cut::Joggers || walk.active() || legAngle!=0;
        auto floor=[&](Vec3 point){ return onInstep?std::max(ankle,contact.floorHeight(point)):0.f; };
        p.y=std::max(p.y,floor(p)+gap);
        p=contact.project(p,gap);
        p.y=std::max(p.y,floor(p)+gap);
        return p;
    }
    return contact.project(p,gap);
}

// The distance field stays in the rest pose: a point near a walking limb is carried back to the
// rest limb, resolved there, and the correction is carried forward again.
Vec3 Simulation::projectCloth(Vec3 p,float gap,int side) const {
    if(!walk.active()) return projectRest(p,gap);
    auto w=walk.weight(p);
    if(garment->bottom()) w[0]=0; // a hand swinging past the hip must not drag a skirt or trousers
    if(side<0 && garment->pants()) w[1]*=smoothBetween(.005f,.035f,std::abs(p.x));
    if(w[0]==0 && w[1]==0) return projectRest(p,gap);
    const Vec3 rest=walk.unpose(p,w,side);
    if(garment->bottom() && w[1]>0) {
        const Vec3 knee=walk.rig->knee[side>=0?side:p.x>0];
        // The posed skin triangles span a curved bend in the rest-space field.
        gap+=.004f*walk.amount*(1.f-smoothBetween(.045f,.105f,std::abs(rest.y-knee.y)));
    }
    const Vec3 fixed=projectRest(rest,gap);
    const Vec3 moved=fixed-rest;
    if(dot(moved,moved)==0) return p;
    return p+walk.pose(fixed,w,side)-walk.pose(rest,w,side);
}

// How far the walking skin under a point moved during the last step.
Vec3 Simulation::bodyMotion(Vec3 p,int side) const {
    if(!walk.active() && !walkBefore.active()) return {};
    auto w=walk.active()?walk.weight(p):walkBefore.weight(p);
    if(garment->bottom()) w[0]=0;
    if(side<0 && garment->pants()) w[1]*=smoothBetween(.005f,.035f,std::abs(p.x));
    const Vec3 rest=walk.unpose(p,w,side);
    return walk.pose(rest,w,side)-walkBefore.pose(rest,w,side);
}

void Simulation::walkTo(const Walk& next) {
    walkBefore=walk;
    if(!walk.active() && !next.active()) return;
    if(legSide.size()!=cloth.positions.size()) {
        legSide.assign(cloth.positions.size(),-1);
        if(garment->pants()) for(const auto& band:limbBands)
            for(int j=band.first;j<band.first+band.count;++j) legSide[j]=band.side>0;
    }
    // Sleeves and trouser legs ride with their limb; the rest of the garment meets it through contact.
    for(const auto& band:limbBands) for(int j=band.first;j<band.first+band.count;++j) {
        if(anchored[j]) continue;
        const Vec3 p=cloth.positions[j];
        auto w=next.active()?next.weight(p):walk.weight(p);
        if(garment->bottom()) w[0]=0;
        const int side=sideOf(j);
        const Vec3 rest=walk.unpose(p,w,side);
        const Vec3 delta=next.pose(rest,w,side)-walk.pose(rest,w,side);
        cloth.positions[j]=p+delta;
        previous[j]=previous[j]+delta;
    }
    walk=next;
}

void Simulation::updateBody(Body b) {
    if(b==body) return;
    updateBody(b,fittingContact(bodyMesh(b,masculine),masculine));
}

float Simulation::supportOffset(Body form,const BodyContact& fitted) const {
    const auto& design=*garment;
    return design.elasticWaist()?fitted.waistHeight()-1.70f*design.supportFraction():
                                (form.height-170.f)*.01f*design.supportFraction();
}

void Simulation::updateBody(Body b,const BodyContact& fitted) {
    stopLegSwing();
    walkTo(Walk{}); // refit from the rest pose; the next walking step poses the new body
    walkBefore=walk;
    const float beforeOffset=supportOffset(body,contact);
    const float lift=supportOffset(b,fitted)-beforeOffset;
    const auto& design=*garment;
    // The limb tables slice the body horizontally and misplace a raised arm.
    // Tops on a posed body follow the same weighted arm rotation as the skin instead.
    const bool posed=!design.bottom() && (body.armAngle!=0 || b.armAngle!=0);
    // Weights are first needed while the body is still neutral: a top built posed is drafted neutral first.
    if(posed && armWeight.empty()) computeArmWeights(bodyMesh(body,masculine));
    const ArmRotation unpose(body,-body.armAngle),wasPosed(body,body.armAngle),nowPosed(b,b.armAngle);
    // ponytail: posed sleeves skip the limb-centre refit, so arm shape edits with raised arms rely on contact alone.
    if(!posed) for(const auto& band:limbBands) {
        Vec3 base=band.center; base.y+=beforeOffset;
        Vec3 before=contact.limbCenter(base.y,band.side,!design.pants(),base);
        Vec3 after=fitted.limbCenter(base.y+lift,band.side,!design.pants(),base);
        Vec3 delta{after.x-before.x,0,after.z-before.z};
        for(int j=band.first;j<band.first+band.count;++j) {
            cloth.positions[j]=cloth.positions[j]+delta;
            previous[j]=previous[j]+delta;
        }
    }
    body=b;
    contact=fitted;
    for(size_t i=0;i<cloth.positions.size();++i) if(!anchored[i]) {
        const Vec3 start=cloth.positions[i];
        Vec3 p=start;
        p.y+=lift;
        if(posed) {
            // Add only the change in the skin's pose. Re-posing a partly weighted point is not an exact
            // inverse, so composing unpose and pose would pull the cloth toward the shoulder on every edit.
            const Vec3 neutral=unpose.blend(start,armWeight[i]);
            const Vec3 moved=neutral+Vec3{0,lift,0};
            p=start+nowPosed.blend(moved,armWeight[i])-wasPosed.blend(neutral,armWeight[i]);
        }
        cloth.positions[i]=projectCloth(p,clearance);
        previous[i]=previous[i]+(cloth.positions[i]-start);
    }
    updateAnchors();
}

void Simulation::swingLegs(float degrees,const Mesh& skin) {
    if(legInfluence.empty()) {
        const auto& weights=avatarRest(masculine).limbWeights;
        if(skin.positions.size()<weights.size()) throw std::invalid_argument("Expected the fitted avatar skin");
        // The display mesh starts with the skin in avatar order, followed by eyes.
        std::vector<size_t> rows(weights.size());
        std::iota(rows.begin(),rows.end(),size_t{0});
        auto y=[&](size_t i){ return skin.positions[i].y; };
        std::sort(rows.begin(),rows.end(),[&](size_t a,size_t b){ return y(a)<y(b); });
        legInfluence.resize(cloth.positions.size());
        for(size_t i=0;i<legInfluence.size();++i) {
            if(anchored[i]) continue;
            const Vec3 p=cloth.positions[i];
            const auto middle=std::lower_bound(rows.begin(),rows.end(),p.y,
                                               [&](size_t j,float height){ return y(j)<height; });
            float best=std::numeric_limits<float>::infinity(),weight=0;
            auto sample=[&](size_t j) {
                const Vec3 d=skin.positions[j]-p;
                if(d.y*d.y>=best) return false;
                const float d2=dot(d,d);
                if(d2<best) { best=d2; weight=weights[j][1]; }
                return true;
            };
            for(auto it=middle;it!=rows.end();++it) if(!sample(*it)) break;
            for(auto it=middle;it!=rows.begin();) if(!sample(*--it)) break;
            legInfluence[i]=LegSwing::influence(p.x,weight);
        }
    }
    moveLegs(degrees);
}

void Simulation::stopLegSwing() {
    moveLegs(0);
    legInfluence.clear();
}

void Simulation::moveLegs(float degrees) {
    if(legAngle==degrees) return;
    const LegSwing before(body,legAngle),after(body,degrees);
    for(size_t i=0;i<legInfluence.size();++i) {
        const float weight=legInfluence[i];
        if(weight==0) continue;
        Vec3& p=cloth.positions[i];
        const Vec3 moved=after.apply(before.inverse(p,weight),weight);
        previous[i]=previous[i]+(moved-p);
        p=moved;
    }
    legAngle=degrees;
}

void Simulation::computeArmWeights(const Mesh& skin) {
    const auto& weights=avatarRest(masculine).limbWeights;
    std::vector<size_t> rows(skin.positions.size());
    std::iota(rows.begin(),rows.end(),size_t{0});
    auto y=[&](size_t j){ return skin.positions[j].y; };
    std::sort(rows.begin(),rows.end(),[&](size_t a,size_t b){ return y(a)<y(b); });
    auto nearest=[&](Vec3 p,bool armOnly) {
        float best=std::numeric_limits<float>::infinity(),weight=0;
        size_t closest=0;
        const auto middle=std::lower_bound(rows.begin(),rows.end(),p.y,
                                           [&](size_t j,float height){ return y(j)<height; });
        auto sample=[&](size_t j) {
            const Vec3 d=skin.positions[j]-p;
            if(d.y*d.y>best) return false;
            if(armOnly && weights[j][0]==0) return true;
            const float d2=dot(d,d);
            // Keep the original skin order when two vertices are equally close.
            if(d2<best || (d2==best && j<closest)) { best=d2; closest=j; weight=weights[j][0]; }
            return true;
        };
        for(auto it=middle;it!=rows.end();++it) if(!sample(*it)) break;
        for(auto it=middle;it!=rows.begin();) if(!sample(*--it)) break;
        return weight;
    };
    std::vector<bool> sleeve(cloth.positions.size());
    for(const auto& band:limbBands) for(int j=band.first;j<band.first+band.count;++j) sleeve[j]=true;
    armWeight.resize(cloth.positions.size());
    // A loose under-sleeve can sit nearer the torso than its own arm, so sleeves only sample arm skin.
    for(size_t i=0;i<armWeight.size();++i) armWeight[i]=nearest(cloth.positions[i],sleeve[i]);
}

// Height of a strap anchor resting on the shoulder. Points beyond the shoulder edge move inward.
float Simulation::shoulderSeat(Vec3 p) const {
    const float upper=.0089f*body.height;
    const float absent=std::numeric_limits<float>::quiet_NaN();
    float seat=contact.shoulderHeight(p.x,p.z,upper,absent);
    for(int step=0;step<8 && !std::isfinite(seat);++step) {
        p.x*=.96f;
        p.z*=.85f;
        seat=contact.shoulderHeight(p.x,p.z,upper,absent);
    }
    return (std::isfinite(seat)?seat:.0082f*body.height)+clearance;
}

Vec3 Simulation::teeShoulderAnchor(Vec3 p) const {
    p.x*=body.shoulder/40.f;
    // Let the free bridge triangles clear the shoulder without dipping into a pinned row.
    p.y=contact.shoulderHeight(p.x,p.z,.0089f*body.height,p.y)+.005f;
    return p;
}

void Simulation::updateAnchors() {
    const auto& design=*garment;
    const float offset=supportOffset(body,contact);
    for(int i:anchorIndices) {
        if(!anchored[i]) continue;
        Vec3 p=restPositions[i];
        if(design.bottom()) {
            p.y+=offset;
            const float gap=design.elasticWaist()?surfaceGap:clearance;
            p=contact.dress(p,gap,0,design.elasticWaist());
            p=contact.project(p,gap);
        } else {
            if(design.sleeved()) {
                p=teeShoulderAnchor({p.x,.0082f*body.height,p.z});
            } else {
                p.x+=std::copysign(1.f,p.x)*.002f*(body.shoulder-40.f);
                p.y=shoulderSeat(p);
            }
        }
        cloth.positions[i]=previous[i]=p;
    }
    if(!design.elasticWaist()) return;

    // Clear the body without cinching a waistband below its relaxed chart circumference.
    Vec3 center{};
    float girth=0;
    for(size_t k=0;k<anchorIndices.size();++k) {
        const Vec3 p=cloth.positions[anchorIndices[k]];
        const Vec3 q=cloth.positions[anchorIndices[(k+1)%anchorIndices.size()]];
        center=center+p;
        girth+=std::hypot(p.x-q.x,p.z-q.z);
    }
    const float target=.01f*design.sizes[size].waistCircCm;
    if(girth>=target || girth<=0) return;
    center=center*(1.f/anchorIndices.size());
    const float scale=target/girth;
    for(int i:anchorIndices) {
        Vec3 p=cloth.positions[i];
        p.x=center.x+(p.x-center.x)*scale;
        p.z=center.z+(p.z-center.z)*scale;
        cloth.positions[i]=previous[i]=contact.project(p,surfaceGap);
    }
}

void Simulation::selfContact() {
    static constexpr float spacing=.006f;
    auto cell=[](float x){return int(std::floor(x/spacing));};
    auto bucket=[](int x,int y,int z){return (uint32_t(x)*73856093u ^ uint32_t(y)*19349663u ^ uint32_t(z)*83492791u)&4095u;};
    std::fill(gridHeads.begin(),gridHeads.end(),-1);
    auto& p=cloth.positions;
    for(int i=0;i<int(p.size());++i) {
        int x=cell(p[i].x),y=cell(p[i].y),z=cell(p[i].z);
        for(int dx=-1;dx<=1;++dx) for(int dy=-1;dy<=1;++dy) for(int dz=-1;dz<=1;++dz)
            for(int j=gridHeads[bucket(x+dx,y+dy,z+dz)];j>=0;j=gridNext[j]) {
                auto d=p[i]-p[j]; float d2=dot(d,d);
                if(d2>=spacing*spacing||d2<=1e-12f) continue;
                auto rest=restPositions[i]-restPositions[j];
                if(dot(rest,rest)<4*spacing*spacing) continue;
                float len=std::sqrt(d2);
                auto corr=d*((spacing-len)/len/(anchored[i]||anchored[j]?1.f:2.f));
                if(!anchored[i]) p[i]=p[i]+corr;
                if(!anchored[j]) p[j]=p[j]-corr;
            }
        int key=bucket(x,y,z); gridNext[i]=gridHeads[key]; gridHeads[key]=i;
    }
}

void Simulation::step(float dt,float wind,float direction) {
    if(!std::isfinite(dt)||dt<=0||dt>.034f) throw std::invalid_argument("Expected a positive simulation timestep <= 34 ms");
    if(dt>1.f/110.f) {
        int substeps=int(std::ceil(dt*120.f));
        for(int sub=0;sub<substeps;++sub) step(dt/substeps,wind,direction);
        return;
    }
    auto& p=cloth.positions;
    const LegSwing legs(body,legAngle);
    const float stature=body.height/170.f,legTop=.89f*stature,legBottom=.77f*stature;
    // Match the height taper in the packed leg weights, even as cloth slides across the skin.
    auto influenceAt=[&](float y,float side){ return side*(1.f-smoothBetween(legBottom,legTop,y)); };
    auto restPoint=[&](Vec3 point) {
        if(legAngle==0 || point.y>=legTop) return point;
        const float side=LegSwing::influence(point.x,1.f);
        float influence=influenceAt(point.y,side);
        Vec3 rest=legs.inverse(point,influence);
        for(int i=0;i<3;++i) {
            const float next=influenceAt(rest.y,side);
            if(std::abs(next-influence)<.004f) break;
            influence=next;
            rest=legs.inverse(point,influence);
        }
        return rest;
    };
    auto posedPoint=[&](Vec3 point) {
        return legs.apply(point,influenceAt(point.y,LegSwing::influence(point.x,1.f)));
    };
    auto project=[&](Vec3 point,float gap,int side=-1) {
        if(legAngle==0 || point.y>=legTop) return projectCloth(point,gap,side);
        const Vec3 rest=restPoint(point);
        const Vec3 seated=projectCloth(rest,gap);
        if(seated.x==rest.x && seated.y==rest.y && seated.z==rest.z) return point;
        // Transfer only the contact correction, so inverse approximation errors cannot accumulate.
        return point+(posedPoint(seated)-posedPoint(rest));
    };
    std::fill(forces.begin(),forces.end(),Vec3{0,-9.81f,0});
    // HW4 Hooke acceleration. Within a garment, particles share the same mass scale.
    const float inverseDensity=1.f/fabric->density;
    // A tank has no rib collar to hold its shape, so its bending braces resist compression weakly
    // and its jersey can buckle into folds.
    const bool buckles=garment->cut==Cut::Tank;
    for(const auto& s:springs) {
        Vec3 d=p[s.b]-p[s.a]; float len=length(d);
        if(len<1e-8f) continue;
        const float k=buckles && !s.surface && len<s.rest ? .25f*s.stiffness : s.stiffness;
        Vec3 acceleration=d*(2100.f*inverseDensity*k*(len-s.rest)/len);
        forces[s.a]=forces[s.a]+acceleration;
        forces[s.b]=forces[s.b]-acceleration;
    }
    if(wind!=0) {
        // Quadratic pressure on the flow relative to the moving cloth (air drag), so cloth already
        // travelling with the wind is pushed less and flapping is damped by the air itself.
        const Vec3 flow={std::cos(direction),.12f,std::sin(direction)};
        const float speed=4.f*wind; // m/s of the breeze; relative flow is measured in units of it
        const float invSpeedDt=1.f/(speed*dt);
        if(restTriangleArea.size()!=cloth.triangles.size()) {
            restTriangleArea.resize(cloth.triangles.size());
            for(size_t t=0;t<cloth.triangles.size();++t) {
                const auto& tri=cloth.triangles[t];
                restTriangleArea[t]=std::max(1e-8f,length(cross(restPositions[tri[1]]-restPositions[tri[0]],
                                                                restPositions[tri[2]]-restPositions[tri[0]])));
            }
        }
        // The body shelters the far side: panels facing away from the wind get a weaker push.
        Vec3 centre{};
        for(const Vec3& q:p) centre=centre+q;
        centre=centre*(1.f/std::max<size_t>(1,p.size()));
        for(size_t t=0;t<cloth.triangles.size();++t) {
            const auto& tri=cloth.triangles[t];
            Vec3 normal=cross(p[tri[1]]-p[tri[0]],p[tri[2]]-p[tri[0]]);
            float area=length(normal);
            if(area<1e-9f) continue;
            const Vec3 moved=(p[tri[0]]-previous[tri[0]])+(p[tri[1]]-previous[tri[1]])+(p[tri[2]]-previous[tri[2]]);
            const Vec3 relative=flow-moved*(invSpeedDt/3.f);
            float pressure=dot(normal,relative)/area;
            const Vec3 middle=(p[tri[0]]+p[tri[1]]+p[tri[2]])*(1.f/3.f);
            const float facing=(middle.x-centre.x)*flow.x+(middle.z-centre.z)*flow.z; // >0 on the lee side
            const float shelter=facing>0 ? std::max(.35f,1.f-facing*12.f) : 1.f;
            // Lump the triangle pressure across its vertices. Rest-area scaling approximates local mass.
            Vec3 acceleration=normal*(shelter*wind*pressure*std::abs(pressure)*2.f*inverseDensity/restTriangleArea[t]);
            for(int i:tri) forces[i]=forces[i]+acceleration;
        }
    }
    // HW4 damped Verlet. The preset is a fraction of velocity lost per 120 Hz step.
    // In wind the air drag above damps flapping, so the cloth keeps more of its own motion.
    const float damping=std::pow(1.f-fabric->damping*(wind!=0?.55f:1.f),120.f*dt);
    const float dtSquared=dt*dt;
    for(int i=0;i<int(p.size());++i) {
        if(anchored[i]) continue;
        Vec3 before=p[i]; p[i]=p[i]+(p[i]-previous[i])*damping+forces[i]*dtSquared; previous[i]=before;
    }
    // Guide tank panels through the arm gap before resolving edge and triangle contact.
    const float support=.01f*(body.height-170.f)*garment->supportFraction();
    for(int i:armholePanels) {
        if(anchored[i]) continue;
        Vec3 fit=restPositions[i];
        fit.y+=support;
        const float shoulder=.00845f*body.height-.55f*std::max(0.f,std::abs(fit.x)-.105f);
        const float ceiling=std::min(fit.y+.015f,shoulder);
        const float side=i%ringSize<ringSize/2?1.f:-1.f;
        const float depth=side*fit.z+.023f+.005f/detail*(panelRows-i/ringSize);
        if(p[i].y<=ceiling && side*p[i].z<=depth) continue;
        Vec3 seated=p[i];
        seated.x=std::clamp(seated.x,fit.x-.024f,fit.x+.024f);
        seated.y=std::min(seated.y,ceiling);
        seated.z=side*std::min(side*seated.z,depth);
        seated.z=contact.panelDepth(seated,side,clearance+.0015f);
        // Release the shaping guide gradually toward the bust ring.
        const float influence=smoothBetween(measureRow,measureRow+5*detail,float(i/ringSize));
        p[i]=project(p[i]+(seated-p[i])*influence,clearance);
    }
    // HW4 Provot (1995) strain limiting. As in Wang et al. (2010), projections
    // handle large strains and bends without making the explicit forces very stiff.
    for(int pass=0;pass<5;++pass) {
        for(const auto& s:springs){
            Vec3 d=p[s.b]-p[s.a]; float len=length(d);
            if(len<1e-8f) continue;
            float error=len-s.rest;
            const float band=s.rest*s.strainLimit;
            const float compression=s.surface && s.strainLimit<.45f ? s.rest*.015f : band;
            float excess=buckles && !s.surface ? std::max(0.f,error-band) : error-std::clamp(error,-compression,band);
            if(excess==0.f) continue;
            auto corr=d*(s.stiffness*excess/len*(anchored[s.a]||anchored[s.b]?1.f:.5f));
            if(!anchored[s.a]) p[s.a]=p[s.a]+corr;
            if(!anchored[s.b]) p[s.b]=p[s.b]-corr;
        }
        for(auto tether:tethers) {
            Vec3 offset=p[tether.particle]-p[tether.anchor];
            float squared=dot(offset,offset);
            if(squared>tether.length*tether.length) {
                // A tape link between two free particles shares the correction, like a spring at its limit.
                // Projecting only one end makes a long chain of links fight the strain limits and jitter.
                Vec3 excess=offset*(1.f-tether.length/std::sqrt(squared));
                if(anchored[tether.anchor]) p[tether.particle]=p[tether.particle]-excess;
                else {
                    p[tether.particle]=p[tether.particle]-excess*.5f;
                    p[tether.anchor]=p[tether.anchor]+excess*.5f;
                }
            }
        }
        if(pass==3) selfContact(); // HW4 spatial hashing for cloth self-collision.
        if(pass>=3) {
            // An edge can cut the shoulder cap even when both endpoints clear it.
            for(const auto& s:springs) if(s.surface) {
                // A small armhole can stretch over the axilla and needs samples along its worn length.
                const float span=std::max(s.rest,length(p[s.a]-p[s.b]));
                int intervals=std::clamp(int(std::ceil(span/.005f)),3,24);
                for(int k=1;k<intervals;++k) {
                    float t=float(k)/intervals;
                    Vec3 sample=p[s.a]*(1-t)+p[s.b]*t;
                    const int side=sideOf(s.a)==sideOf(s.b)?sideOf(s.a):-1;
                    Vec3 correction=project(sample,surfaceGap,side)-sample;
                    float a=anchored[s.a]?0.f:1-t,b=anchored[s.b]?0.f:t;
                    const float distance=length(correction);
                    if(distance<1e-6f) continue;
                    correction=correction*std::min(1.f,.004f/distance);
                    // A sample next to a seat cannot move the free endpoint by a large lever arm.
                    const float weight=std::max(.25f,a*a+b*b);
                    p[s.a]=p[s.a]+correction*(a/weight);
                    p[s.b]=p[s.b]+correction*(b/weight);
                }
            }
            for(auto f:cloth.triangles) {
                Vec3 center=(p[f[0]]+p[f[1]]+p[f[2]])*(1.f/3.f);
                const int side=sideOf(f[0])==sideOf(f[1]) && sideOf(f[1])==sideOf(f[2])?sideOf(f[0]):-1;
                Vec3 correction=project(center,surfaceGap,side)-center;
                int free=3-anchored[f[0]]-anchored[f[1]]-anchored[f[2]];
                const float distance=length(correction);
                if(free && distance>1e-6f) {
                    const Vec3 push=correction*std::min(3.f/free,.006f/distance);
                    for(int i:f) if(!anchored[i]) p[i]=p[i]+push;
                }
            }
        }
        if(pass==4 && garment->cut==Cut::Sweatshirt) {
            // Support the fabric above the cuff so it cannot fold below the wrist opening.
            const ArmRotation armsDown(body,-body.armAngle),armsUp(body,body.armAngle);
            constexpr std::array<float,2> wristWeight{1.f,0.f};
            const float wrist=.00535f*body.height;
            for(const size_t cuff:{limbBands.size()/2-1,limbBands.size()-1}) {
                for(int row=0;row<10*detail;++row) {
                    const auto& band=limbBands[cuff-row];
                    const float floor=wrist+.006f*row/detail;
                    for(int i=band.first;i<band.first+band.count;++i) {
                        Vec3 neutral=armsDown.apply(walk.unpose(p[i],wristWeight),band.side);
                        if(neutral.y>=floor) continue;
                        neutral.y=floor;
                        p[i]=walk.pose(armsUp.apply(neutral,band.side),wristWeight);
                    }
                }
            }
        }
        for(int i=0;i<int(p.size());++i) if(!anchored[i]) p[i]=project(p[i],clearance,sideOf(i));
    }
    elapsed+=dt; rmsSpeed=0; insideCount=0; maxPenetration=0;
    const float slip=std::pow(1.f-fabric->friction,120.f*dt);
    for(int i=0;i<int(p.size());++i) {
        Vec3 v=p[i]-previous[i];
        Vec3 touch=project(p[i],surfaceGap+.0005f,sideOf(i))-p[i];
        float gap=length(touch);
        if(gap>1e-5f) {
            // HW4 friction scales contact motion relative to the previous position.
            // The skinned-body distance field gives the direction for tangential slip.
            Vec3 n=touch*(1.f/gap);
            // As in XRTailor's obstacle friction, slip is measured against the moving body surface,
            // so a walking limb drags the cloth resting on it.
            const Vec3 surface=bodyMotion(p[i],sideOf(i));
            const Vec3 relative=v-surface;
            float vn=dot(relative,n);
            previous[i]=p[i]-surface-(relative-n*vn)*slip-n*(std::max(vn,0.f)*.2f);
            const Vec3 rest=restPoint(p[i]);
            float depth=length(contact.project(rest,0)-rest);
            if(depth>1e-5f) { ++insideCount; maxPenetration=std::max(maxPenetration,depth); }
        }
        rmsSpeed+=dot(v,v);
    }
    rmsSpeed=std::sqrt(rmsSpeed/p.size())/dt;
    updateStretch();
}

void Simulation::updateStretch() {
    const auto& p=cloth.positions;
    std::fill(stretch.begin(),stretch.end(),0.f);
    for(const auto& s:springs) if(s.surface){
        float e=std::max(0.f,length(p[s.b]-p[s.a])/s.rest-1.f);
        stretch[s.a]+=e; stretch[s.b]+=e;
    }
    for(int i=0;i<int(p.size());++i) stretch[i]*=inverseEdgeCount[i];
}
} // namespace closet
