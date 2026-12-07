#include "avatar.hpp"
#include "catalog.hpp"
#include "cloth_math.hpp"
#include <algorithm>
#include <cstdlib>
#include <optional>
#include <set>
#include <stdexcept>
#include <string_view>

namespace closet {
using namespace cloth_math;
namespace {
constexpr int perimeter=Simulation::ringSize, halfCols=perimeter/2, rows=Simulation::panelRows;
constexpr int id(int row,int col) { return row*perimeter+(col+perimeter)%perimeter; }
constexpr auto centerBackTape=[] {
    std::array<int,rows+1> tape{};
    for(int row=0;row<=rows;++row) tape[row]=id(rows-row,3*perimeter/4);
    return tape;
}();
Fabric teeFabric(Fabric catalogFabric) {
    // A process-wide override keeps the pattern, body and cached drapes comparable.
    static const auto override=[]() -> std::optional<Fabric> {
        const char* value=std::getenv("MYCLOSET_FABRIC_OVERRIDE");
        if(!value || !*value) return std::nullopt;
        for(std::size_t i=0;i<std::size(fabricPresets);++i)
            if(std::string_view(value)==fabricPresets[i].name)
                return std::optional{static_cast<Fabric>(i)};
        if(std::string_view(value)=="PolyBlendAiry") return std::optional{Fabric::PerformanceKnit};
        if(std::string_view(value)=="CottonPolyKnit") return std::optional{Fabric::AirismCotton};
        throw std::invalid_argument("Unknown MYCLOSET_FABRIC_OVERRIDE preset");
    }();
    return override.value_or(catalogFabric);
}
bool neckband(int vertex) {
    const int row=vertex/perimeter,col=vertex%halfCols;
    return row>=rows-3*Simulation::detail && row<=rows &&
        std::min(col,halfCols-col)>=11*Simulation::detail;
}
float tankTop(float sideAngle,float neckline,float underarm,float shoulder,int outer,int inner,bool racerback,bool roundStrap) {
    // sideAngle runs from the side seam to the center of one pattern panel.
    const float outerAngle=2.f*outer/halfCols,innerAngle=2.f*inner/halfCols;
    const float outerY=shoulder-.012f,innerY=shoulder;
    if(sideAngle<outerAngle) {
        float t=sideAngle/outerAngle;
        const float square=t*t;
        const float arc=racerback?square*square:square;
        // Round the last part of the armhole into the shoulder strap.
        constexpr float shoulderBlend=.35f;
        const float u=std::max(0.f,(t-(1.f-shoulderBlend))/shoulderBlend);
        const float rounded=arc+(roundStrap?(racerback?4.f:2.f)*shoulderBlend*u*u*(1.f-u):0.f);
        return blend(underarm,outerY,rounded);
    }
    if(sideAngle<=innerAngle) return outerY+(innerY-outerY)*(sideAngle-outerAngle)/(innerAngle-outerAngle);
    float t=std::cos(sideAngle*pi*.5f)/std::cos(innerAngle*pi*.5f);
    const float scoop=1.f-std::sqrt(std::max(0.f,1.f-t*t));
    return neckline+(innerY-neckline)*scoop;
}
}

Simulation::Simulation(Body b,int itemIndex,int sizeIndex,bool male)
    : Simulation(b,itemIndex,sizeIndex,male,fittingContact(bodyMesh(b,male),male)) {}

Simulation::Simulation(Body b,int itemIndex,int sizeIndex,bool male,const BodyContact& fitted)
    : body(b),item(itemIndex),size(sizeIndex),masculine(male),garment(nullptr),contact(fitted) {
    if(item<0||item>=int(items.size())||size<0||size>2) throw std::invalid_argument("Invalid garment or size");
    garment=&items[item];
    fabric=&fabricPreset(garment->tee()?teeFabric(garment->fabric):garment->fabric);
    const Body posed=b;
    if(!garment->bottom() && b.armAngle!=0) {
        // Draft and seat the top on the neutral arm before carrying it into the pose.
        b.armAngle=0;
        body=b;
        contact=fittingContact(bodyMesh(b,male),male);
    }
    if(garment->pants()) draftTrousers();
    else draftPanels();
    const auto& design=*garment;
    // Easy Wide Pants use an elastic band and a drawstring at the drafted rise.
    const bool hasElastic=design.elasticWaist() || std::string_view(design.productId)=="470923";
    auto braces=std::move(springs);
    std::set<std::pair<int,int>> edges;
    auto spring=[&](int a,int b,float k,bool surface,float limit) {
        if(a>b) std::swap(a,b);
        if(!edges.emplace(a,b).second) return;
        const bool waistband=surface && hasElastic && a/perimeter==b/perimeter &&
            (design.pants()?b<2*perimeter:a>=(rows-1)*perimeter);
        // A sewn crew-neck band carries tension along the opening.
        if(surface && design.sleeved() && neckband(a) && neckband(b))
            limit=std::min(limit,.018f);
        springs.push_back({a,b,length(cloth.positions[b]-cloth.positions[a]),
                           waistband?.44f:k,surface,waistband?.45f:limit});
    };
    // HW4 structural edges follow the quad sides; the shared triangle edge is one
    // shear diagonal. The other shear diagonal and two-apart bends are braces.
    for(size_t i=0;i<cloth.triangles.size();++i) {
        const auto& tri=cloth.triangles[i];
        for(int k=0;k<3;++k) {
            const bool diagonal=k==(i%2?2:1); // addQuad emits {a,b,d}, then {b,c,d}.
            // The quad sides along its two rings run across the grain.
            const bool across=k==(i%2?1:0);
            const float stiffness=diagonal?fabric->ksShear:fabric->ksStretch*(across?fabric->crossStretch:1.f);
            const float strain=fabric->strainLimit*(across?fabric->crossStrain:1.f);
            spring(tri[k],tri[(k+1)%3],stiffness,true,strain);
        }
    }
    for(auto s:braces) spring(s.a,s.b,s.stiffness,false,s.strainLimit);
    restPositions=cloth.positions;
    const float offset=supportOffset(b,contact);
    std::vector<bool> onLimb(cloth.positions.size());
    const float hemY=design.pants()?limbBands.back().center.y+offset:0;
    const bool sweatshirt=design.cut==Cut::Sweatshirt;
    const float cuffY=sweatshirt?limbBands.back().center.y+offset:0;
    const float wristY=.00545f*body.height, elbowY=.0068f*body.height;
    for(const auto& band:limbBands) {
        Vec3 base=band.center; base.y+=offset;
        Vec3 delta{};
        if(design.pants()) {
            // Seat an overlong leg above the sole, distributing the break up the shin.
            delta.y=std::max(0.f,.052f-hemY)*std::clamp((.37f-base.y)/(.37f-hemY),0.f,1.f);
        }
        if(sweatshirt && cuffY<wristY) {
            // Seat the cuff at the wrist and let the excess sleeve length gather above it.
            delta.y=(wristY-cuffY)*std::clamp((elbowY-base.y)/(elbowY-cuffY),0.f,1.f);
        }
        const float sampleY=design.pants()?std::max(.082f,base.y+delta.y):base.y+delta.y;
        Vec3 center=contact.limbCenter(sampleY,band.side,!design.pants(),base);
        delta.x=center.x-base.x; delta.z=center.z-base.z;
        const float sleeveFit=sweatshirt ? 1.f-smoothBetween(.00725f*body.height,.0077f*body.height,sampleY) : 0.f;
        const float armRadius=sweatshirt ? (contact.armGirth(sampleY,band.side)+.075f)/ellipsePerimeter(band.count,.85f) : 0.f;
        for(int j=band.first;j<band.first+band.count;++j) {
            cloth.positions[j]=cloth.positions[j]+delta;
            if(sleeveFit>0) {
                // Thread the long tube around the forearm before contact resolves its surface.
                const float angle=2*pi*(j-band.first)/band.count;
                const Vec3 seated={center.x-band.side*armRadius*std::cos(angle),cloth.positions[j].y,
                                   center.z+.85f*armRadius*std::sin(angle)};
                cloth.positions[j]=cloth.positions[j]*(1.f-sleeveFit)+seated*sleeveFit;
            }
            onLimb[j]=true;
        }
    }
    for(size_t j=0;j<cloth.positions.size();++j) {
        Vec3& p=cloth.positions[j]; p.y+=offset;
        const bool fittedPanel=design.cut==Cut::Tank && j/perimeter>measureRow;
        if(!onLimb[j] && !fittedPanel && (design.bottom() || p.y<body.height*.00790f) &&
           (!design.pants() || p.y>body.height*.00505f)) p=contact.dress(p,clearance);
        p=projectCloth(p,clearance);
    }
    previous=cloth.positions;
    anchored.resize(previous.size());
    for(int i:anchorIndices) anchored[i]=1;
    // Long-range, tension-only constraints carry the weight to the straps or waistband.
    // Transverse slack lets the panel wrap around the body without stretching its length.
    for(int i=0;i<int(previous.size());++i) if(!anchored[i]) {
        for(int side=0;side<(design.bottom()?1:2);++side) {
            int anchor=-1;
            float limit=1e5f;
            for(int j:anchorIndices) {
                if(!design.bottom() && (restPositions[j].x>0)!=(side==1)) continue;
                Vec3 d=restPositions[i]-restPositions[j];
                const float slack=design.mens?.035f:.12f;
                float bound=length(d)*(design.mens?1.004f:1.015f)+slack*std::hypot(d.x,d.z)+.001f;
                if(bound<limit) {anchor=j; limit=bound;}
            }
            if(anchor>=0) tethers.push_back({i,anchor,limit});
        }
    }
    // Longer tape tethers limit accumulated strain under load, inspired by Wang et al. (2010).
    auto tetherTape=[&](const auto& tape) {
        for(size_t span:{1,2*detail,6*detail}) {
            // Keep the high-point shoulder tapes on sleeved cuts free to slide during body edits.
            if(span>1 && design.sleeved() && !design.lengthFromCenterBack) break;
            for(size_t k=span;k<tape.size();++k) {
                if(anchored[tape[k]]) continue;
                float bound=0;
                for(size_t j=k-span+1;j<=k;++j)
                    bound+=length(restPositions[tape[j]]-restPositions[tape[j-1]]);
                tethers.push_back({tape[k],tape[k-span],bound});
            }
        }
    };
    for(const auto& tape:backTapes) tetherTape(tape);
    if(design.lengthFromCenterBack && !design.bottom()) tetherTape(centerBackTape);
    stretch.resize(previous.size()); forces.resize(previous.size());
    inverseEdgeCount.resize(previous.size());
    for(const auto& s:springs) if(s.surface){ ++inverseEdgeCount[s.a]; ++inverseEdgeCount[s.b]; }
    for(auto& count:inverseEdgeCount) count=1.f/std::max(1.f,count);
    gridHeads.resize(4096); gridNext.resize(previous.size());
    updateAnchors();
    if(!(posed==b)) updateBody(posed,fitted);
}

void Simulation::addQuad(int a,int b,int c,int d) {
    cloth.triangles.push_back({a,b,d});
    cloth.triangles.push_back({b,c,d});
}

float Simulation::backLengthCm(const std::vector<Vec3>& points) const {
    float tape=0;
    for(const auto& path:backTapes)
        for(size_t i=1;i<path.size();++i) tape+=length(points[path[i]]-points[path[i-1]]);
    return tape*50;
}

float Simulation::centerBackLengthCm(const std::vector<Vec3>& points) const {
    float metres=0;
    for(std::size_t i=1;i<centerBackTape.size();++i)
        metres+=length(points[centerBackTape[i]]-points[centerBackTape[i-1]]);
    return metres*100.f;
}

void Simulation::draftPanels() {
    constexpr float patternHeight=1.70f;
    const Item& design=*garment;
    const auto& dims=design.sizes[size];
    const float lengthM=.01f*dims.lengthCm;
    static constexpr int bustRow=measureRow, hipRow=measureRow;
    const bool tee=design.sleeved(), oversized=design.cut==Cut::OversizedTee, sweatshirt=design.cut==Cut::Sweatshirt;
    const float bustHeight=oversized || (design.mens && design.cut==Cut::Tank) ? .661f : .682f;
    constexpr float waistHeight=.610f;
    const float panelDepth=oversized?.57f:(tee?.66f:.72f);
    const float ellipse=ellipsePerimeter(perimeter,panelDepth);
    const float neckHalf=oversized?.080f:.075f;
    constexpr float neckSideDepth=.024f;
    const float stature=.01f*body.height;
    const float hps=contact.shoulderHeight(stature*.045f,-.025f,stature*.88f,stature*.845f);
    const float offset=supportOffset(body,contact);
    const float neckY=hps-offset;
    const float sleeveUnderarm=(oversized?.691f:.702f)*stature-offset;
    constexpr float innerCap=.009f,outerCap=.024f;
    const std::string_view product=design.productId;
    const bool ribbed=product=="427391";
    const bool racerback=product=="433735";
    const bool dryTank=product=="437410";
    const bool straightCrew=product=="422992" || product=="435193";
    const int outer=(ribbed || dryTank ? 4 : 5)*detail;
    const int inner=(tee?11:8)*detail;
    const auto fittedCrown=[&](float x,float z,float crown,float seamX) {
        const float fit=smoothBetween(0,.045f,seamX-std::abs(x));
        if(fit==0) return crown;
        const float seat=teeShoulderAnchor({x,crown+offset,z}).y;
        return blend(crown,seat-offset,fit);
    };
    float shoulderX=0,shoulderY=0;
    if(tee) {
        // Grade along the curved shoulder seam after fitting its crown to the wearer.
        const float halfSpan=.005f*dims.shoulderCm, drop=halfSpan-.205f;
        const float run=.114f+.40f*drop, fall=.066f+.9165f*drop;
        float scale=(halfSpan-neckHalf)/std::hypot(run,fall);
        if(design.tee()) {
            float low=0,high=(halfSpan-neckHalf)/run;
            const int seamSteps=inner-outer;
            for(int pass=0;pass<18;++pass) {
                scale=(low+high)*.5f;
                const float seamX=neckHalf+run*scale;
                Vec3 previous{neckHalf,fittedCrown(neckHalf,0,neckY+innerCap,seamX),0};
                float tape=neckHalf;
                for(int step=1;step<=seamSteps;++step) {
                    const float t=float(step)/seamSteps;
                    const float x=blend(neckHalf,seamX,t), crown=neckY+innerCap-t*fall*scale;
                    const Vec3 next{x,fittedCrown(x,0,crown,seamX),0};
                    tape+=length(next-previous);
                    previous=next;
                }
                if(tape<halfSpan) low=scale; else high=scale;
            }
        }
        shoulderX=neckHalf+run*scale;
        shoulderY=neckY+innerCap-fall*scale-outerCap;
    }
    const float shoulder=neckY/patternHeight;
    const float frontTop=shoulder-(dryTank?.145f:racerback?.155f:ribbed?.157f:.151f)/patternHeight;
    const float backTop=shoulder-(dryTank?.065f:racerback?.076f:.092f)/patternHeight;
    const float underarm=shoulder-(dryTank?.215f:.208f)/patternHeight;
    const float strapWidth=dryTank?.035f:racerback?.038f:ribbed?.037f:.048f;
    const float innerStrap=ribbed?.104f:.111f;
    const float hem=(tee?.840f:shoulder)-lengthM/patternHeight;
    const float waistM=dims.waistCircCm*.01f;
    const float hipM=dims.hipCircCm*.01f;
    const float hipDepth=std::min(.18f,lengthM*.5f);
    const float slitM=.01f*dims.slitLengthCm;
    const int slitTop=slitM>0 ? std::clamp(int(std::lround(hipRow*slitM/(lengthM-hipDepth))),1,hipRow-1) : 0;
    constexpr int backColumn=perimeter*3/4;
    for(int row=0;row<=rows;++row) for(int c=0;c<perimeter;++c){
        const int mirror=(perimeter+halfCols-c)%perimeter;
        float a=2*pi*std::min(c,mirror)/perimeter-pi/2;
        float sx=c==mirror?0.f:(c<mirror?1.f:-1.f)*std::sin(a),cz=std::cos(a); Vec3 pos;
        float skirtGirth=0;
        if(design.bottom()) {
            float depth, girth, fold=0;
            if(row>=hipRow) {
                float t=float(rows-row)/(rows-hipRow);
                depth=t*hipDepth;
                girth=waistM+(hipM-waistM)*t*(2-t);
            } else {
                if(slitTop && row<slitTop)
                    depth=lengthM-slitM*float(row)/slitTop;
                else
                    depth=hipDepth+(lengthM-hipDepth-slitM)*float(hipRow-row)/(hipRow-slitTop);
                float t=(depth-hipDepth)/(lengthM-hipDepth);
                girth=hipM*(1.f-.035f*t);
                if(design.flaredHem) girth+=hipM*.395f*smoothBetween(.47f,1.f,t);
            }
            if(design.flaredHem)
                fold=smoothBetween(hipDepth,hipDepth+.45f*(lengthM-hipDepth),depth)*(.012f+.010f*depth/lengthM)*
                    (.72f*std::cos(9*a+.3f)+.28f*std::cos(5*a));
            skirtGirth=girth;
            float radius=girth/ellipse;
            pos={sx*(radius+fold),patternHeight*waistHeight-depth,cz*(.72f*radius+fold)};
        } else {
            // One level ring just below the armholes measures exactly twice the published flat width.
            float sideAngle=2.f*std::min(c%halfCols,halfCols-c%halfCols)/halfCols;
            const bool racerBackPanel=racerback && cz<0;
            float top=tankTop(sideAngle,cz>0?frontTop:backTop,underarm,shoulder,outer,inner,racerBackPanel,!ribbed);
            // The ribbed tank has a modest shirttail hem that rises at each side seam.
            const float hemRise=ribbed?.024f:(racerback?.047f:0.f);
            float bottom=hem+hemRise*std::pow(std::abs(sx),6.f);
            if(tee) bottom+=.012f*std::pow(std::max(0.f,cz),2.f);
            float y=row<=bustRow ? bottom+(bustHeight-bottom)*float(row)/bustRow
                                 : bustHeight+(top-bustHeight)*float(row-bustRow)/(rows-bustRow);
            const float centerZ=-.012f+.014f*smoothBetween(.53f,.62f,y)+.007f*smoothBetween(.65f,.715f,y)-.014f*smoothBetween(.736f,.806f,y);
            float waist=std::clamp((bustHeight-y)/.10f,0.f,1.f);
            float hip=std::clamp((waistHeight-y)/.10f,0.f,1.f);
            float taper=tee ? 1.f+(oversized?.035f:.050f)*std::clamp((bustHeight-y)/(bustHeight-hem),0.f,1.f)
                            : 1.f-(ribbed?.047f:.021f)*waist+(ribbed?.055f:.066f)*hip;
            if(tee && !oversized)
                taper=straightCrew?1.f+.018f*waist:1.f-.050f*waist+.045f*hip;
            if(sweatshirt)
                taper*=blend(.86f,1.f,smoothBetween(0,.15f,float(row)/bustRow));
            if(dryTank) taper=1.f-.070f*waist+.022f*hip;
            if(racerback) taper=1.f+.018f*waist+.103f*hip;
            float radius=.02f*dims.chestFlatCm*taper/ellipse;
            float ripple=(.003f*std::cos(5*a+8*y)+.002f*std::sin(8*a-5*y))*hip;
            float backInset=1;
            if(racerBackPanel) {
                if(row>bustRow) backInset-=.18f*std::abs(cz)*float(row-bustRow)/(rows-bustRow);
                else ripple+=.004f*std::cos(14*a)*smoothBetween(.2f,.8f,-cz)*smoothBetween(0,6.f*detail,float(bustRow-row));
            }
            // The front and back panels turn toward each other as they reach the shoulder seam.
            float depthScale=1.f-.75f*smoothBetween(.728f,.850f,y);
            pos={sx*(radius+ripple)*backInset,patternHeight*y,centerZ+cz*(panelDepth*radius+ripple)*depthScale};
            if(!tee && row>bustRow) {
                const float k=sideAngle*halfCols*.5f;
                const float outerStrap=innerStrap+strapWidth;
                float rim=innerStrap*std::abs(sx)/std::cos(pi*inner/halfCols);
                if(k<inner) rim=blend(outerStrap,innerStrap,(k-outer)/(inner-outer));
                if(k<outer) {
                    const float t=k/outer;
                    // Front and back share the underarm vertex. Flatten the lateral
                    // tangent there so the armhole leaves the side seam smoothly.
                    const float taper=std::max(0.f,1.f-2.5f*t);
                    const float rounded=ribbed?t:t*(1.f-taper*taper);
                    rim=blend(radius,outerStrap,rounded);
                    if(racerBackPanel) rim-=.074f*std::sin(pi*rounded);
                }
                if(racerBackPanel && k>inner) rim*=backInset;
                pos.x=std::copysign(blend(std::abs(pos.x),rim,smoothBetween(bustRow,rows,float(row))),sx);
                if(k>0 && (row<rows || k<outer || k>inner)) {
                    // Fit the upper panel on its own side of the torso before the opening wraps the arm.
                    const Vec3 worn={-std::abs(pos.x),pos.y+offset,pos.z};
                    const float fitted=contact.panelDepth(worn,cz>0?1.f:-1.f,clearance);
                    pos.z=blend(pos.z,fitted,smoothBetween(bustRow,bustRow+3*detail,float(row)));
                }
                armholePanels.push_back(id(row,c));
            }
            if(tee && row<bustRow) {
                // Excess panel width hangs in long folds to either side of the flatter front.
                float hang=1.f-float(row)/bustRow;
                float across=std::abs(sx),crease=across-.66f-.09f*hang;
                float folds=std::exp(-85.f*crease*crease)-.80f*std::exp(-120.f*(crease+.14f)*(crease+.14f));
                pos.z+=cz*(oversized?.021f:.010f)*folds*smoothBetween(0,.7f,hang);
            }
        }
        if(tee && row>bustRow) {
            // Grade the armhole over the shoulder. Extra shoulder width falls down the upper arm.
            const float side= c<halfCols/2 || c>perimeter-halfCols/2 ? -1.f : 1.f;
            const float k=std::min(c%halfCols,halfCols-c%halfCols);
            const float front=c<=halfCols?1.f:-1.f;
            Vec3 rim;
            if(k<=outer) {
                float t=k/outer;
                // Let the two halves meet with a common tangent at the underarm.
                constexpr float underarmArc=.38f;
                const float taper=std::max(0.f,1.f-t/underarmArc);
                const float eased=t*(1.f-taper*taper);
                rim={side*blend(.171f,shoulderX,eased),blend(sleeveUnderarm,shoulderY,eased),
                     front*(.065f*std::sin(t*pi*.75f)+.004f*t)};
            } else if(k<=inner) {
                float t=(k-outer)/(inner-outer);
                rim={side*(shoulderX+(neckHalf-shoulderX)*t),shoulderY+(neckY-shoulderY)*t,
                     front*blend(.050f,neckSideDepth,t)};
            } else {
                // Use even angular spacing around the opening. Uniform lateral spacing
                // leaves a long first edge where the collar turns into the shoulder.
                const float angle=(pi*.5f)*(k-inner)/(halfCols*.5f-inner);
                const float arc=std::sin(angle);
                rim={side*neckHalf*std::cos(angle),neckY-(front>0?.024f:.006f)*arc,
                     front*blend(neckSideDepth,front>0?.072f:.047f,arc)};
            }
            float ratio=float(row-bustRow)/(rows-bustRow);
            Vec3 chest=cloth.positions[id(bustRow,c)];
            pos=chest*(1-ratio)+rim*ratio;
        }
        cloth.positions.push_back(pos);
        if(design.flaredHem && c==perimeter-1) {
            float circumference=0;
            for(int k=0;k<perimeter;++k)
                circumference+=length(cloth.positions[id(row,k+1)]-cloth.positions[id(row,k)]);
            // The gathers consume fabric within the published waist and hip tapes.
            const float scale=skirtGirth/circumference;
            for(int k=0;k<perimeter;++k) {
                auto& point=cloth.positions[id(row,k)];
                point.x*=scale;
                point.z*=scale;
            }
        }
    }
    // The two lips of the walking slit share a single vertex at its apex.
    const int slitBase=int(cloth.positions.size());
    for(int row=0;row<slitTop;++row) {
        Vec3& original=cloth.positions[id(row,backColumn)];
        float gap=.004f*(1-float(row)/slitTop);
        Vec3 other=original;
        original.x+=gap;
        other.x-=gap;
        cloth.positions.push_back(other);
    }
    auto panelVertex=[&](int row,int column,int sector) {
        if(row<slitTop && column==backColumn && sector>=backColumn) return slitBase+row;
        return id(row,column);
    };
    // Both half-panels share their side-edge particles: a permanently sewn side seam.
    for(int r=0;r<rows;++r) for(int c=0;c<perimeter;++c)
        addQuad(panelVertex(r,c,c),panelVertex(r,c+1,c),panelVertex(r+1,c+1,c),panelVertex(r+1,c,c));
    if(design.bottom()) {
        for(int c=0;c<perimeter;++c) anchorIndices.push_back(id(rows,c));
    } else {
        // Bridge each shoulder between front and back. The unbridged edges form neck and armholes.
        // A narrow tee bridge buckles if its front-to-back edges are packed around the pins.
        const int across=tee?2*(1+detail):4*detail;
        const int columns=inner-outer+1;
        for(int side: {0,1}) {
            int bridge[8*detail+1][6*detail+1];
            for(int j=0;j<=across;++j) for(int k=0;k<columns;++k) {
                int front= side==0 ? outer+k : halfCols-inner+k;
                int back=(perimeter-front)%perimeter;
                Vec3 a=cloth.positions[id(rows,front)],bpos=cloth.positions[id(rows,back)];
                if(j==0) bridge[j][k]=id(rows,front);
                else if(j==across) bridge[j][k]=id(rows,back);
                else {
                    float t=float(j)/across;
                    Vec3 p=a*(1-t)+bpos*t;
                    Vec3 mid=(a+bpos)*.5f;
                    const float outwards=float(side?k:columns-1-k)/(columns-1);
                    // A strap is drafted at the height where its anchors will rest, so it lies flat on the shoulder.
                    const float crown=tee ? mid.y+innerCap+(outerCap-innerCap)*outwards
                                          : shoulderSeat({mid.x+std::copysign(.002f*(body.shoulder-40.f),mid.x),0,mid.z})-offset;
                    const float peak=design.tee()?fittedCrown(std::abs(mid.x),mid.z,crown,shoulderX):crown;
                    p.y+=(peak-mid.y)*std::sin(pi*t);
                    bridge[j][k]=int(cloth.positions.size()); cloth.positions.push_back(p);
                    // A tank strap rests on the shoulder across its whole width. A tee hangs from its seam line.
                    if(tee ? j==across/2 && std::abs(p.x)<.165f : true) anchorIndices.push_back(bridge[j][k]);
                }
            }
            for(int j=0;j<across;++j) for(int k=0;k+1<columns;++k)
                addQuad(bridge[j][k],bridge[j][k+1],bridge[j+1][k+1],bridge[j+1][k]);
            auto& backTape=backTapes[side];
            for(int j=across/2;j<=across;++j) backTape.push_back(bridge[j][side?0:columns-1]);
            for(int r=rows-1;r>=0;--r) backTape.push_back(id(r,side?halfCols+inner:perimeter-inner));
            if(tee) {
                std::vector<int> hole;
                const int sideColumn=side?halfCols:0, towardsFront=side?-1:1;
                for(int k=0;k<=outer;++k) hole.push_back(id(rows,sideColumn+towardsFront*k));
                for(int j=1;j<=across;++j) hole.push_back(bridge[j][side?columns-1:0]);
                for(int k=outer-1;k>0;--k) hole.push_back(id(rows,sideColumn-towardsFront*k));
                addSleeve(std::move(hole),side?1:-1);
            }
        }
        float low=-.12f,high=.22f;
        auto hemWeight=[](int i){return std::max(0.f,1.f-float(i/perimeter)/bustRow);};
        auto liftedLength=[&](const auto& backTape,float lift) {
            float tape=0;
            for(size_t k=1;k<backTape.size();++k) {
                const int a=backTape[k-1],b=backTape[k];
                Vec3 d=cloth.positions[b]-cloth.positions[a];
                d.y+=lift*(hemWeight(b)-hemWeight(a));
                tape+=length(d);
            }
            return tape;
        };
        for(int pass=0;pass<20;++pass) {
            const float lift=(low+high)*.5f;
            const float tape=design.lengthFromCenterBack ? liftedLength(centerBackTape,lift)
                                                        : liftedLength(backTapes[0],lift);
            if(tape>lengthM) low=lift; else high=lift;
        }
        for(int i=0;i<bustRow*perimeter;++i) cloth.positions[i].y+=high*hemWeight(i);
    }
    const float bend=fabric->ksStretch*fabric->ksBend;
    const float bendLimit=std::clamp(.008f/fabric->ksBend,.015f,.12f);
    auto brace=[&](int a,int b,float k,float limit) { springs.push_back({a,b,0,k,false,limit}); };
    // The ribbed finish on a crew neck reinforces its bend springs.
    const float neckBending=std::min(.95f,4.5f*bend);
    auto bendBrace=[&](int a,int b) {
        const bool band=tee && neckband(a) && neckband(b);
        brace(a,b,band?neckBending:bend,band?.25f*bendLimit:bendLimit);
    };
    for(int r=0;r<=rows;++r) for(int c=0;c<perimeter;++c) {
        if(r<rows) brace(panelVertex(r,c,c),panelVertex(r+1,c+1,c),.5f*fabric->ksShear,fabric->strainLimit);
        if(r+2<=rows) {
            bendBrace(id(r,c),id(r+2,c));
            if(r<slitTop && c==backColumn)
                brace(panelVertex(r,c,c),panelVertex(r+2,c,c),.75f*bend,bendLimit);
        }
        if(r>=slitTop || c+1!=backColumn)
            bendBrace(panelVertex(r,c,c),panelVertex(r,c+2,c));
    }
    if(tee) {
        // Long chords resist broad folds that barely shorten a two-edge chord.
        // The sewn yoke retains some structure even on lighter knits.
        constexpr int span=4*detail;
        const float panelBend=std::clamp((fabric->ksBend-.15f)*3.5f,0.f,.68f);
        for(int r=0;r<=rows;r+=detail) {
            const float stiffness=r>=rows-8*detail ? std::max(panelBend,.38f) : panelBend;
            if(stiffness==0.f) continue;
            const float limit=blend(.023f,.005f,stiffness/.68f);
            for(int c=0;c<perimeter;c+=detail) {
                if(r+span<=rows) brace(id(r,c),id(r+span,c),stiffness,limit);
                brace(id(r,c),id(r,c+span),stiffness,limit);
            }
        }
    }
}
} // namespace closet
