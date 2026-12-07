#include "catalog.hpp"
#include "cloth_math.hpp"
#include <algorithm>

namespace closet {
using namespace cloth_math;

// Sew a tube directly to its opening. The topological seam shares particles with the body panel.
void Simulation::extendBand(std::vector<int>& edge,const std::vector<Vec3>& points,int side,Vec3 center) {
    const int n=int(edge.size()),first=int(cloth.positions.size());
    const bool hasBend=limbBands.size()>=2 && limbBands[limbBands.size()-2].side==side;
    const float shear=.5f*fabric->ksShear, bend=fabric->ksStretch*fabric->ksBend;
    const float bendLimit=std::clamp(.008f/fabric->ksBend,.015f,.12f);
    cloth.positions.insert(cloth.positions.end(),points.begin(),points.end());
    for(int k=0;k<n;++k) {
        int j=(k+1)%n;
        if(side>0) {
            addQuad(first+k,first+j,edge[j],edge[k]);
            springs.push_back({first+k,edge[j],0,shear,false,fabric->strainLimit});
        } else {
            addQuad(edge[k],edge[j],first+j,first+k);
            springs.push_back({edge[k],first+j,0,shear,false,fabric->strainLimit});
        }
        springs.push_back({first+k,first+(k+2)%n,0,bend,false,bendLimit});
        if(hasBend)
            springs.push_back({limbBands[limbBands.size()-2].first+k,first+k,0,bend,false,bendLimit});
    }
    for(int k=0;k<n;++k) edge[k]=first+k;
    limbBands.push_back({first,n,side,center});
}

void Simulation::addSleeve(std::vector<int> hole,int side) {
    const auto& d=garment->sizes[size];
    std::vector<Vec3> root;
    Vec3 origin{};
    for(int i:hole) { root.push_back(cloth.positions[i]); origin=origin+cloth.positions[i]; }
    const int n=int(hole.size());
    origin=origin*(1.f/n);
    const Vec3 shoulder=root[n/2];
    // The center-back tape crosses half the shoulder before running down the outer sleeve.
    const float sleeve=.01f*(d.sleeveFromBackCm-d.shoulderCm*.5f);
    const bool longSleeve=garment->cut==Cut::Sweatshirt;
    const float cuffDepth=.85f;
    const float support=(.01f*body.height-1.70f)*garment->supportFraction();
    const float arm=contact.armGirth(shoulder.y-.86f*sleeve+support,side);
    const float ease=garment->cut==Cut::OversizedTee?.115f:.065f;
    const float circumference=longSleeve ? .21f : arm>0 ? arm+ease : .008f*d.chestFlatCm;
    const float radius=circumference/ellipsePerimeter(n,cuffDepth);
    Vec3 cuff{origin.x+side*.44f*sleeve,0,origin.z+.008f};
    float dx=cuff.x+side*radius-shoulder.x, dz=cuff.z-shoulder.z;
    // Pitch the cuff with the hanging arm while preserving the outer sleeve tape.
    const float tilt=.50f*radius;
    cuff.y=shoulder.y-std::sqrt(std::max(0.f,sleeve*sleeve-dx*dx-dz*dz))-tilt;
    const int sleeveRows=longSleeve ? 24*detail : 9*detail;
    for(int r=1;r<=sleeveRows;++r) {
        float t=float(r)/sleeveRows;
        const float cuffFit=longSleeve ? smoothBetween(.13f,.055f,sleeve*(1.f-t)) : 0.f;
        Vec3 center=origin*(1-t)+cuff*t;
        const Vec3 cuffSeam=shoulder*(1-t)+(cuff+Vec3{side*radius,tilt,0})*t;
        std::vector<Vec3> ring;
        for(int k=0;k<n;++k) {
            float a=2*pi*k/n;
            Vec3 end=cuff+Vec3{-side*radius*std::cos(a),-tilt*std::cos(a),radius*cuffDepth*std::sin(a)};
            Vec3 point=root[k]*(1-t)+end*t;
            // The inside sleeve leaves the armhole outward before curving down to the cuff.
            const float inner=std::max(0.f,std::cos(a));
            const float rise=std::max(0.f,root[k].y-end.y)+.035f;
            const float roundness=inner*inner*t*(1-t)*(1-t);
            point.x+=side*.10f*roundness;
            point.y+=rise*roundness;
            if(longSleeve)
                point=point+Vec3{-side*.024f*(1.f+std::cos(a)),0,.025f*std::sin(a)}*std::sin(pi*t);
            if(cuffFit>0) {
                const Vec3 fitted=cuffSeam+Vec3{-side*radius*(1.f+std::cos(a)),
                                                -tilt*(1.f+std::cos(a)),radius*cuffDepth*std::sin(a)};
                point=point*(1.f-cuffFit)+fitted*cuffFit;
            }
            ring.push_back(point);
        }
        extendBand(hole,ring,side,center);
        // Rib binding keeps the wrist opening round as surplus cloth gathers above it.
        if(cuffFit>0) for(int k=0;k<n/2;++k)
            springs.push_back({hole[k],hole[k+n/2],0,.45f*fabric->ksStretch*cuffFit,false,.06f});
    }
}

void Simulation::draftTrousers() {
    const auto& design=*garment;
    const auto& d=design.sizes[size];
    constexpr int n=ringSize,legCols=n/2, hipRow=trouserHipRow, forkRow=11*detail;
    const float waist=.01f*d.waistCircCm, hip=.01f*d.hipCircCm;
    const float thigh=.02f*d.thighFlatCm, inseam=.01f*d.inseamCm;
    // shortcut: use a straight leg for unpublished cuff widths until an actual hem tape is available.
    const float cuff=d.hemFlatCm>0?.02f*d.hemFlatCm:thigh;
    const int legRows=std::clamp(int(std::ceil(inseam*detail/.02f)),4*detail,27*detail);
    const float waistY=1.70f*design.supportFraction();
    // These charts omit rise. Draft it from the hip ease and hold it fixed when the wearer changes.
    const bool wide=design.cut==Cut::WideTrousers, jogger=design.cut==Cut::Joggers;
    const float rise=jogger ? std::max(.21f,contact.waistHeight()-.0047f*body.height+.024f) :
                             (wide?.251f:.227f)+.14f*(hip-waist);
    const float crotchY=waistY-rise;
    const float legDepth=wide?.86f:(jogger?.98f:1.03f);
    constexpr float hipDepth=.74f, hipDrop=.13f;
    const float hipUnit=ellipsePerimeter(n,hipDepth);
    std::array<Vec3,legCols> profile{};
    for(int k=0;k<legCols;++k) {
        float a=2*pi*k/legCols, x=-std::cos(a);
        // Round the peak of the pressed crease over a few columns on either side.
        constexpr float creaseRadius=.12f;
        const float across=std::abs(x);
        const float rounded=across<creaseRadius
            ? across*across/(2.f*creaseRadius)
            : across-.5f*creaseRadius;
        const float crease=design.cut==Cut::Trousers ? 1.f-.22f*rounded/(1.f-.5f*creaseRadius) : 1.f;
        profile[k]={x,0,legDepth*std::sin(a)*crease};
    }
    float legUnit=0;
    for(int k=0;k<legCols;++k) legUnit+=length(profile[k]-profile[(k+1)%legCols]);
    const float thighRadius=thigh/legUnit;
    auto fork=[&](int column){
        int side=(column>=n/4 && column<=3*n/4)?1:-1;
        int k=(side>0?column-n/4:n+n/4-column)%legCols;
        return Vec3{side*thighRadius*(1+profile[k].x),crotchY,thighRadius*profile[k].z};
    };
    std::array<int,n> previous{},ring{};
    for(int row=0;row<=forkRow;++row) {
        for(int c=0;c<n;++c) {
            // Front and back converge to one crotch vertex, splitting the seat into two leg openings.
            if(row==forkRow && c==3*n/4) {ring[c]=ring[n/4]; continue;}
            float a=2*pi*c/n;
            float t=std::min(1.f,float(row)/hipRow);
            float radius=(waist+(hip-waist)*t*(2-t))/hipUnit;
            const float rearRise=.020f*std::max(0.f,-std::sin(a));
            Vec3 p{-radius*std::cos(a),waistY-hipDrop*t+rearRise,hipDepth*radius*std::sin(a)};
            if(row>hipRow) {
                const float s=float(row-hipRow)/(forkRow-hipRow);
                const Vec3 crotch=fork(c);
                // Round the seat into the leg openings while keeping vertical ring spacing.
                const float across=s*s*(3.f-2.f*s);
                p={blend(p.x,crotch.x,across),blend(p.y,crotch.y,s),blend(p.z,crotch.z,across)};
            }
            ring[c]=int(cloth.positions.size());
            cloth.positions.push_back(p);
            if(!row) anchorIndices.push_back(ring[c]);
        }
        if(row) for(int c=0;c<n;++c) {
            int j=(c+1)%n;
            addQuad(ring[c],ring[j],previous[j],previous[c]);
            springs.push_back({ring[c],previous[j],0,.5f*fabric->ksShear,false,fabric->strainLimit});
        }
        previous=ring;
    }
    for(int side:{-1,1}) {
        std::vector<int> opening(legCols);
        for(int k=0;k<legCols;++k) opening[k]=ring[(n+n/4+side*k)%n];
        Vec3 inner{0,crotchY,0};
        for(int row=1;row<=legRows;++row) {
            const float t=float(row)/legRows;
            float girth=cuff+(thigh-cuff)*std::pow(1-t,wide?.76f:(jogger?.69f:1.21f));
            if(jogger) {
                float ankle=std::clamp((1-t)/.095f,0.f,1.f);
                girth+=.085f*t*ankle*ankle*(3-2*ankle);
            }
            float rx=girth/legUnit;
            Vec3 center{side*std::max(rx+.004f*t,blend(thighRadius,.116f,t)),0,0};
            float innerX=center.x-side*rx, step=inseam/legRows;
            // Walk the actual inside seam. Its diagonal sections consume material length too.
            center.y=inner.y-std::sqrt(std::max(0.f,step*step-(innerX-inner.x)*(innerX-inner.x)));
            inner={innerX,center.y,0};
            std::vector<Vec3> points;
            for(Vec3 v:profile) points.push_back(center+Vec3{side*rx*v.x,0,rx*v.z});
            extendBand(opening,points,side,center);
        }
    }
    if(d.lengthCm<=0) return;

    // Fit the published side tape by changing the rise alone, preserving hip and leg dimensions.
    const float outseam=.01f*d.lengthCm;
    float fixedLength=0;
    for(int row=1;row<=hipRow;++row)
        fixedLength+=length(cloth.positions[row*n]-cloth.positions[(row-1)*n]);
    Vec3 previousSide=cloth.positions[forkRow*n];
    for(int i=0;i<legRows;++i) {
        const Vec3 next=cloth.positions[limbBands[i].first+legCols/2];
        fixedLength+=length(next-previousSide);
        previousSide=next;
    }
    float low=hipDrop,high=outseam;
    for(int pass=0;pass<20;++pass) {
        const float targetRise=(low+high)*.5f;
        float sideLength=fixedLength;
        Vec3 previous=cloth.positions[hipRow*n];
        for(int row=hipRow+1;row<=forkRow;++row) {
            Vec3 p=cloth.positions[row*n];
            p.y+=(rise-targetRise)*float(row-hipRow)/(forkRow-hipRow);
            sideLength+=length(p-previous);
            previous=p;
        }
        if(sideLength<outseam) low=targetRise; else high=targetRise;
    }
    const float shift=rise-(low+high)*.5f;
    for(int row=hipRow+1;row<=forkRow;++row) {
        const float offset=shift*float(row-hipRow)/(forkRow-hipRow);
        const int count=row==forkRow?n-1:n;
        for(int c=0;c<count;++c) cloth.positions[row*n+c].y+=offset;
    }
    for(auto& band:limbBands) {
        band.center.y+=shift;
        for(int j=0;j<band.count;++j) cloth.positions[band.first+j].y+=shift;
    }
}
} // namespace closet
