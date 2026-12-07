#include "renderer.hpp"
#include "simulation/avatar.hpp"
#include "simulation/cloth_math.hpp"
#ifndef GL_SILENCE_DEPRECATION
#define GL_SILENCE_DEPRECATION
#endif
#include "opengl.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include <stb_image.h>

namespace closet {
namespace {
constexpr int lightResolution=1024;
constexpr unsigned char utPrintPng[]={
#include "uniqlo-488247-print.inc"
};
constexpr unsigned char berkeleyPrintPng[]={
#include "berkeley-crew-print.inc"
};
Vec3 sub(Vec3 a, Vec3 b) { return {a.x-b.x,a.y-b.y,a.z-b.z}; }
Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x};
}
void add(Vec3& a, Vec3 b) { a.x+=b.x; a.y+=b.y; a.z+=b.z; }
float length(Vec3 a) { return std::sqrt(a.x*a.x+a.y*a.y+a.z*a.z); }

constexpr char vs[] = R"GLSL(#version 330 core
layout(location=0) in vec3 p;
layout(location=1) in vec3 n;
layout(location=2) in float elongation;
layout(location=3) in float trim;
layout(location=4) in vec3 grain;
uniform mat3 basis;
uniform vec2 scale;
uniform float focus;
uniform int mode;
out vec3 normal, yarn, lightPoint;
out vec2 screen;
out float strain, edge;
void main() {
    normal=n; strain=elongation; edge=trim; yarn=grain;
    if(mode==0) {
        vec2 corner=vec2((gl_VertexID<<1)&2,gl_VertexID&2);
        screen=corner*2.-1.;
        gl_Position=vec4(screen,.9999,1);
    } else {
        vec3 key=normalize(vec3(-.80,.86,.64));
        vec3 right=normalize(cross(vec3(0,1,0),key)), up=cross(key,right);
        vec3 d=p-vec3(0,.92,0);
        vec3 lightClip=vec3(dot(d,right)/.74,dot(d,up)/1.10,-dot(d,key)/1.30);
        lightPoint=.5+.5*lightClip;
        if(mode==4) { gl_Position=vec4(lightClip,1); return; }
        vec3 view=transpose(basis)*(p-vec3(0,focus,0));
        screen=view.xy/scale;
        gl_Position=vec4(screen,-view.z*.25,1);
    }
}
)GLSL";
constexpr char fs[] = R"GLSL(#version 330 core
in vec3 normal, yarn, lightPoint;
in vec2 screen;
in float strain, edge;
uniform int mode;
uniform vec3 eye;
uniform sampler2DShadow lightDepth;
uniform sampler2D shirtPrint;
uniform vec4 printPlacement; // Top, width, height, and whether the ink replaces the fabric color.
uniform vec3 fabricColor;
uniform vec4 footShadow[2];
uniform vec4 textile; // Yarn structure, cycles per metre, contrast and fiber sheen.
uniform vec4 tailoring; // Cut, rest seam height, hip radius or cuff plane, and roughness.
uniform vec2 scale;
uniform float focus;
uniform bool grayBackdrop;
out vec4 outColor;
float ellipse(vec2 p, vec2 radii) {
    vec2 v=p/radii;
    return exp(-dot(v,v));
}
float rib(float x) {
    // Fade yarn finer than a pixel to avoid moire when the viewer zooms out.
    return cos(x*6.283185)*(1.-smoothstep(.2,.55,fwidth(x)));
}
float yarnPattern(vec2 uv, int structure) {
    if(structure==0) { // Knit loops.
        return .42*rib(uv.x + .16*rib(uv.y)) + .18*rib(uv.y*1.4);
    }
    if(structure==1) { // Rib channels with much finer cross courses.
        return .70*rib(uv.x*.42) + .18*rib(uv.x) + .12*rib(uv.y*1.3);
    }
    if(structure==2) { // Fine mesh openings.
        return -.82*rib(uv.x + uv.y)*rib(uv.x - uv.y);
    }
    if(structure==3) { // Plain over-under weave.
        return .55*rib(uv.x)*rib(uv.y) + .20*rib(uv.x*2.);
    }
    if(structure==4) { // Diagonal twill ribs.
        return .64*rib(uv.x*.61 - uv.y*.47) + .24*rib(uv.x)*rib(uv.y);
    }
    if(structure==5) { // Irregular spun linen yarn.
        return .48*rib(uv.x + .16*rib(uv.x*.36)) + .36*rib(uv.y + .19*rib(uv.y*.37));
    }
    if(structure==7) {
        return .58*rib(uv.x*.61 - uv.y*.47) + .34*rib(uv.y + .19*rib(uv.y*.37));
    }
    if(structure==8 || structure==9) { // Break the diagonal into warp and weft rather than continuous stripes.
        float warp=rib(uv.x);
        return .67*rib(uv.x*.61-uv.y*.47)*(.56+.44*warp)+.25*warp*rib(uv.y);
    }
    return .26*rib(uv.x) + .16*rib(uv.y*1.4);
}
float fabricDetail(vec3 rest, int structure, float frequency) {
    // Blend projections using the rest surface normal. A single cylindrical
    // coordinate pinches between the legs and puts a seam in every sleeve.
    vec3 w=abs(cross(dFdx(rest),dFdy(rest)));
    w/=max(max(w.x,w.y),max(w.z,1.e-12));
    w*=w;
    w/=max(dot(w,vec3(1)),1.e-6);
    vec3 p=rest*frequency;
    return dot(w,vec3(yarnPattern(p.zy,structure),yarnPattern(p.xz,structure),
                      yarnPattern(p.xy,structure)));
}
float stitch(float distance) {
    return 1.-smoothstep(.0006,.0014+fwidth(distance),abs(distance));
}
float denimFleck(vec2 p) {
    // Four stable dye samples, blended and filtered so the mottling does not shimmer.
    vec2 f=fract(p);
    f=f*f*(3.-2.*f);
    vec4 h=fract(dot(floor(p),vec2(.1031,.11369))+vec4(0.,.1031,.11369,.21679));
    h=fract(h*(h+19.19)*(2.*h));
    float visible=1.-smoothstep(.25,.65,max(fwidth(p.x),fwidth(p.y)));
    return (mix(mix(h.x,h.y,f.x),mix(h.z,h.w,f.x),f.y)-.5)*visible;
}
void main() {
    if(mode==0) {
        vec3 sky=vec3(190./255.);
        if(!grayBackdrop) {
            vec3 floorTone=vec3(.810,.756,.750), wallTone=vec3(.863,.804,.800);
            sky=mix(floorTone,wallTone,smoothstep(-.92,.45,screen.y));
            float softbox=ellipse(screen-vec2(-.20,.35),vec2(1.10,1.04));
            sky=mix(sky,vec3(.943,.908,.890),softbox);
        }
        vec2 floorPos=screen*scale+vec2(0.,focus*sqrt(1.-eye.y*eye.y));
        float shadow=.12*ellipse(floorPos-vec2(.055,-.007),vec2(.38,.040));
        for(int i=0;i<2;++i)
            shadow+=.22*ellipse(floorPos-footShadow[i].xy,footShadow[i].zw);
        outColor=vec4(sky*(1.-shadow),1); return;
    }
    vec3 norm=normalize(normal);
    if(dot(norm,eye)<0.) norm=-norm;
    vec3 key=normalize(vec3(-.80,.86,.64));
    float diffuse=max(dot(norm,key),0.);
    float fill=max(dot(norm,normalize(vec3(.82,.35,.47))),0.);
    vec2 texel=1./vec2(textureSize(lightDepth,0));
    float sun=0., bias=.00065+.0011*(1.-diffuse);
    for(int y=-1;y<=1;++y) for(int x=-1;x<=1;++x)
        sun+=texture(lightDepth,vec3(lightPoint.xy+vec2(x,y)*texel*2.2,lightPoint.z-bias))/9.;
    float rim=pow(1.-max(dot(eye,norm),0.),3.);
    float back=max(dot(norm,normalize(vec3(-.25,.48,-.84))),0.);
    float ambient=(.26+.08*(.5+.5*norm.y))*mix(.74,1.,sun);
    // The catalog swatches are display RGB. Apply studio irradiance in linear light.
    float light=ambient+.58*diffuse*mix(.25,1.,sun)+.16*fill+.16*back;
    vec3 col;
    if(mode==1) {
        float softKey=smoothstep(-.22,.86,dot(norm,key));
        float matteLight=(.58+.25*softKey+.11*fill+.05*back)*mix(.91,1.,sun);
        // Cream jersey over the form: warm in shadow, with a soft fabric sheen at grazing angles.
        col=mix(vec3(.80,.71,.58),vec3(.95,.90,.80),sqrt(matteLight))*sqrt(matteLight)+.035*rim*vec3(1,.95,.86);
    } else if(mode==5) {
        // Hair: strands run down each column, with a soft sheen along the key light.
        float strands=.55*rib(yarn.x*14.3239+.35*sin(yarn.y*7.))+.45*rib(yarn.x*37.2+1.3*sin(yarn.y*11.+yarn.x*3.));
        float sheen=pow(max(0.,dot(norm,normalize(key+eye))),22.)*sun;
        float softKey=smoothstep(-.3,.9,dot(norm,key));
        float hairLight=(.42+.42*softKey+.10*fill+.06*back)*mix(.80,1.,sun);
        col=vec3(.205,.145,.110)*sqrt(hairLight)*(1.+.12*strands)+vec3(.10,.085,.07)*sheen*(.7+.3*strands)+.012*rim;
    } else if(mode==3) {
        float t=clamp(strain/.30,0.,1.);
        vec3 cold=vec3(.048,.40,.39), middle=vec3(.98,.71,.26), hot=vec3(.79,.16,.16);
        col=t<.5 ? mix(cold,middle,t*2.) : mix(middle,hot,(t-.5)*2.);
        col*=.86+.14*diffuse;
    } else {
        int structure=int(textile.x);
        bool denim=structure==8 || structure==9;
        float grain=fabricDetail(yarn,structure,textile.y)*textile.z;
        float binding=1.-smoothstep(.004,.007,edge);
        float seam=1.-smoothstep(.0004,.0012+fwidth(edge),abs(edge-.007));
        vec3 albedo=pow(fabricColor,vec3(2.2));
        if(denim) {
            // Keep the larger dye variation visible when the weave filters out at full-figure scale.
            float depth=tailoring.y-yarn.y;
            float fleck=denimFleck(vec2(yarn.x+.61*yarn.z,yarn.y)*210.);
            float legFade=ellipse(vec2(abs(yarn.x)-.57*tailoring.z,depth-.30),vec2(.56*tailoring.z,.20));
            float wash=(structure==8 ? .26 : .09)*legFade;
            albedo=mix(albedo,vec3(.59,.71,.79),wash)*(1.+.23*fleck);
        }
        float fabricLight=(light+.10)*(1.+grain-.065*binding-.042*seam);
        vec3 irradiance=albedo*fabricLight;
        if(printPlacement.x>0. && yarn.z>.025) {
            vec2 uv=vec2(yarn.x/printPlacement.y+.5,(printPlacement.x-yarn.y)/printPlacement.z);
            vec4 ink=texture(shirtPrint,uv);
            vec3 inkColor=pow(ink.rgb,vec3(2.2));
            vec3 inkBase=printPlacement.w>0. ? vec3(fabricLight) : irradiance;
            irradiance=mix(irradiance,inkColor*inkBase,ink.a);
        }
        // The broad fiber lobe is strongest at grazing angles. Keep it separate
        // from the key-light highlight so matte fibers never get a white glaze.
        float roughness=tailoring.w;
        float halfAngle=max(0.,dot(norm,normalize(key+eye)));
        float spec=pow(halfAngle,mix(72.,9.,roughness))*sun*diffuse;
        float grazing=rim*(.18+.48*diffuse*sun+.34*back);
        irradiance+=vec3(.017*spec*(1.-roughness));
        irradiance+=textile.w*grazing*(.016+.14*albedo);
        col=pow(max(irradiance,vec3(0)),vec3(1./2.2));
        bool crewNeck=tailoring.x==1. || tailoring.x==6.;
        if(crewNeck && yarn.y>1.32 && abs(yarn.x)<.105) {
            float neckband=1.-smoothstep(.013,.018,edge);
            col*=1.-.12*neckband-.10*stitch(edge-.015);
        }
        if(crewNeck && yarn.y<1.27)
            col*=1.-.075*stitch(edge-.017)-.050*stitch(edge-.020);
        if(tailoring.x==6.) {
            float cuffDepth=yarn.y-.5*abs(yarn.x)-tailoring.z;
            float sleeve=smoothstep(.25,.27,abs(yarn.x));
            float cuff=sleeve*(1.-smoothstep(.051,.055,cuffDepth));
            col*=1.+cuff*(.12*fabricDetail(yarn,1,480.)-.065)-.10*sleeve*stitch(cuffDepth-.054);
        }
        if(tailoring.x==2. || tailoring.x==3.) {
            float depth=tailoring.y-yarn.y;
            float waistband=1.-smoothstep(.03,.034,depth);
            float seams=stitch(depth-.033);
            float front=smoothstep(.012,.04,yarn.z);
            float pocket=abs(yarn.x)-tailoring.z*(.66+2.0*depth);
            seams+=front*stitch(pocket)*smoothstep(.032,.04,depth)*(1.-smoothstep(.15,.17,depth));
            if(tailoring.x==2.) {
                float fly=yarn.x-.018*(1.-smoothstep(.115,.155,depth));
                seams+=front*stitch(fly)*smoothstep(.032,.04,depth)*(1.-smoothstep(.15,.16,depth));
                if(denim) {
                    float hem=smoothstep(.22,.26,depth)*stitch(edge-.013);
                    col=mix(col,vec3(.71,.74,.73),(.20*hem+.14*min(seams,1.))*(structure==8 ? 1. : .65));
                }
            } else {
                // The flap and stitching follow the rest-space side panel as the leg moves.
                vec2 panel=abs(vec2(yarn.z,depth-.345))-vec2(.059,.076);
                float box=max(panel.x,panel.y);
                float outside=smoothstep(.10,.15,abs(yarn.x));
                col*=1.+outside*.055*(1.-smoothstep(-.002,.003,box));
                seams+=outside*(stitch(box)+stitch(depth-.300)*(1.-smoothstep(-.002,.004,panel.x)));
                if(depth>.60) col*=1.-.12*(1.-smoothstep(.025,.030,edge));
            }
            col*=1.-.07*waistband-.18*min(seams,1.);
        }
        if(tailoring.x==4.) {
            float depth=tailoring.y-yarn.y;
            float band=1.-smoothstep(.028,.032,depth);
            col*=1.-.10*band-.08*stitch(depth-.031);
        }
        if(tailoring.x==5. && yarn.z<-.025) {
            float backSeam=yarn.y-tailoring.y-.19*abs(yarn.x);
            col*=1.-.12*stitch(backSeam)*(1.-smoothstep(.070,.096,abs(yarn.x)));
        }
    }
    outColor=vec4(col,1);
}
)GLSL";

GLuint compile(GLenum type,const char* source) {
    GLuint shader=glCreateShader(type);
    glShaderSource(shader,1,&source,nullptr);
    glCompileShader(shader);
    GLint ok=0;
    glGetShaderiv(shader,GL_COMPILE_STATUS,&ok);
    if(!ok) {
        char log[4096]={};
        glGetShaderInfoLog(shader,sizeof(log),nullptr,log);
        glDeleteShader(shader);
        throw std::runtime_error(std::string("Studio shader compilation failed: ")+log);
    }
    return shader;
}

GLuint linkFragment(GLuint vertex,const char* source) {
    GLuint fragment=compile(GL_FRAGMENT_SHADER,source),p=glCreateProgram();
    glAttachShader(p,vertex); glAttachShader(p,fragment); glLinkProgram(p);
    glDeleteShader(fragment);
    GLint ok=0; glGetProgramiv(p,GL_LINK_STATUS,&ok);
    if(!ok) {
        char log[4096]={}; glGetProgramInfoLog(p,sizeof(log),nullptr,log);
        glDeleteProgram(p);
        throw std::runtime_error(std::string("Studio shader link failed: ")+log);
    }
    return p;
}

// ImGui and the screenshot path share this context with the offscreen targets.
struct GLState {
    GLint viewport[4], drawFB, readFB, activeProgram, vertexArray, arrayBuffer, activeTexture, textures[2], samplers[2], renderbuffer, depthFunc;
    GLfloat polygonOffsetFactor, polygonOffsetUnits;
    GLboolean depthMask, colorMask[4];
    static constexpr GLenum flags[]={GL_BLEND,GL_SCISSOR_TEST,GL_CULL_FACE,GL_DEPTH_TEST,
                                     GL_FRAMEBUFFER_SRGB,GL_MULTISAMPLE,GL_POLYGON_OFFSET_FILL};
    GLboolean enabled[std::size(flags)];
    GLState() {
        glGetIntegerv(GL_VIEWPORT,viewport);
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&drawFB);
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&readFB);
        glGetIntegerv(GL_CURRENT_PROGRAM,&activeProgram);
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&vertexArray);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&arrayBuffer);
        glGetIntegerv(GL_ACTIVE_TEXTURE,&activeTexture);
        for(int unit:{1,0}) {
            glActiveTexture(GL_TEXTURE0+unit);
            glGetIntegerv(GL_TEXTURE_BINDING_2D,&textures[unit]);
            glGetIntegerv(GL_SAMPLER_BINDING,&samplers[unit]);
            glBindSampler(unit,0);
        }
        glGetIntegerv(GL_RENDERBUFFER_BINDING,&renderbuffer);
        glGetIntegerv(GL_DEPTH_FUNC,&depthFunc);
        glGetFloatv(GL_POLYGON_OFFSET_FACTOR,&polygonOffsetFactor);
        glGetFloatv(GL_POLYGON_OFFSET_UNITS,&polygonOffsetUnits);
        glGetBooleanv(GL_DEPTH_WRITEMASK,&depthMask);
        glGetBooleanv(GL_COLOR_WRITEMASK,colorMask);
        for(std::size_t i=0;i<std::size(flags);++i) enabled[i]=glIsEnabled(flags[i]);
    }
    ~GLState() {
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER,drawFB);
        glBindFramebuffer(GL_READ_FRAMEBUFFER,readFB);
        glBindRenderbuffer(GL_RENDERBUFFER,renderbuffer);
        for(int unit=0;unit<2;++unit) {
            glActiveTexture(GL_TEXTURE0+unit);
            glBindTexture(GL_TEXTURE_2D,textures[unit]);
            glBindSampler(unit,samplers[unit]);
        }
        glActiveTexture(activeTexture);
        glViewport(viewport[0],viewport[1],viewport[2],viewport[3]);
        glUseProgram(activeProgram);
        glBindVertexArray(vertexArray);
        glBindBuffer(GL_ARRAY_BUFFER,arrayBuffer);
        glDepthFunc(depthFunc);
        glPolygonOffset(polygonOffsetFactor,polygonOffsetUnits);
        glDepthMask(depthMask);
        glColorMask(colorMask[0],colorMask[1],colorMask[2],colorMask[3]);
        for(std::size_t i=0;i<std::size(flags);++i) { if(enabled[i]) glEnable(flags[i]); else glDisable(flags[i]); }
    }
};
}

Renderer::Renderer() {
    GLState state;
    GLuint vert=compile(GL_VERTEX_SHADER,vs);
    try {
        program=linkFragment(vert,fs);
        depthProgram=linkFragment(vert,"#version 330 core\nvoid main(){}");
    } catch(...) {
        glDeleteShader(vert);
        if(program) glDeleteProgram(program);
        throw;
    }
    glDeleteShader(vert);
    glUseProgram(depthProgram);
    glUniform1i(glGetUniformLocation(depthProgram,"mode"),4);
    modeLoc=glGetUniformLocation(program,"mode");
    cameraLoc=glGetUniformLocation(program,"eye");
    basisLoc=glGetUniformLocation(program,"basis");
    scaleLoc=glGetUniformLocation(program,"scale");
    focusLoc=glGetUniformLocation(program,"focus");
    colorLoc=glGetUniformLocation(program,"fabricColor");
    textileLoc=glGetUniformLocation(program,"textile");
    tailoringLoc=glGetUniformLocation(program,"tailoring");
    printPlacementLoc=glGetUniformLocation(program,"printPlacement");
    footLoc=glGetUniformLocation(program,"footShadow[0]");
    grayBackdropLoc=glGetUniformLocation(program,"grayBackdrop");
    glUseProgram(program);
    glUniform1i(glGetUniformLocation(program,"shirtPrint"),1);
    auto loadPrint=[](unsigned& texture,const unsigned char* png,int bytes,float borderAlpha,const char* name) {
        int width=0,height=0;
        auto* ink=stbi_load_from_memory(png,bytes,&width,&height,nullptr,4);
        if(!ink) throw std::runtime_error(std::string("Unable to load the ")+name+" chest print");
        glGenTextures(1,&texture);
        glBindTexture(GL_TEXTURE_2D,texture);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,width,height,0,GL_RGBA,GL_UNSIGNED_BYTE,ink);
        stbi_image_free(ink);
        glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_BORDER);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_BORDER);
        const float neutral[]={1,1,1,borderAlpha};
        glTexParameterfv(GL_TEXTURE_2D,GL_TEXTURE_BORDER_COLOR,neutral);
    };
    loadPrint(shirtPrint,utPrintPng,int(sizeof(utPrintPng)),1.f,"ONE PIECE UT");
    loadPrint(berkeleyPrint,berkeleyPrintPng,int(sizeof(berkeleyPrintPng)),0.f,"Berkeley Powerblend");
    glGenFramebuffers(1,&studio);
    glGenRenderbuffers(1,&studioColor); glGenRenderbuffers(1,&studioDepth);
    glGenVertexArrays(1,&backgroundVao);
    glGenVertexArrays(1,&vao); glBindVertexArray(vao);
    glGenBuffers(1,&vbo); glBindBuffer(GL_ARRAY_BUFFER,vbo);
    glGenBuffers(1,&ebo); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,ebo);
    constexpr size_t offsets[]={offsetof(Vertex,p),offsetof(Vertex,n),offsetof(Vertex,elongation),
                                offsetof(Vertex,trim),offsetof(Vertex,grain)};
    constexpr int sizes[]={3,3,1,1,3};
    for(GLuint i=0;i<5;++i) {
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i,sizes[i],GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<const void*>(offsets[i]));
    }
    glGenVertexArrays(1,&depthVao); glBindVertexArray(depthVao);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,ebo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(Vec3),nullptr);
    glGenTextures(1,&lightDepth);
    glBindTexture(GL_TEXTURE_2D,lightDepth);
    glTexImage2D(GL_TEXTURE_2D,0,GL_DEPTH_COMPONENT24,lightResolution,lightResolution,0,GL_DEPTH_COMPONENT,GL_UNSIGNED_INT,nullptr);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_COMPARE_MODE,GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_COMPARE_FUNC,GL_LEQUAL);
    glGenFramebuffers(1,&lightFramebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER,lightFramebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,lightDepth,0);
    glDrawBuffer(GL_NONE); glReadBuffer(GL_NONE);
    if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)
        throw std::runtime_error("Unable to allocate fitting room shadow map");
}

Renderer::~Renderer() {
    glDeleteTextures(1,&shirtPrint);
    glDeleteTextures(1,&berkeleyPrint);
    glDeleteFramebuffers(1,&lightFramebuffer); glDeleteTextures(1,&lightDepth);
    glDeleteVertexArrays(1,&depthVao);
    glDeleteFramebuffers(1,&studio);
    glDeleteRenderbuffers(1,&studioColor); glDeleteRenderbuffers(1,&studioDepth);
    glDeleteVertexArrays(1,&backgroundVao);
    glDeleteVertexArrays(1,&vao);
    glDeleteBuffers(1,&vbo); glDeleteBuffers(1,&ebo);
    glDeleteProgram(program);
    glDeleteProgram(depthProgram);
}
void Renderer::release(Target& t) {
    glDeleteFramebuffers(1,&t.framebuffer);
    glDeleteRenderbuffers(1,&t.depth);
    glDeleteTextures(1,&t.texture);
    t={};
}

void Renderer::smoothCloth(std::vector<Vec3>& positions,const std::vector<std::array<int,3>>& triangles,
                           const std::vector<float>& trim) {
    // Two passes at lambda 1/2 remove the seam zigzag. Boundary vertices average along the edge.
    for(int pass=0;pass<2;++pass) {
        smoothSum.assign(positions.size(),{});
        smoothCount.assign(positions.size(),0.f);
        for(const auto& f:triangles) for(int k=0;k<3;++k) {
            const int u=f[k],v=f[(k+1)%3];
            const bool edgeU=trim[u]==0,edgeV=trim[v]==0;
            if(!edgeU || edgeV) { add(smoothSum[u],positions[v]); smoothCount[u]+=1; }
            if(!edgeV || edgeU) { add(smoothSum[v],positions[u]); smoothCount[v]+=1; }
        }
        for(size_t i=0;i<positions.size();++i) if(smoothCount[i]>0) {
            const Vec3 mean{smoothSum[i].x/smoothCount[i],smoothSum[i].y/smoothCount[i],smoothSum[i].z/smoothCount[i]};
            const Vec3 p=positions[i];
            positions[i]={.5f*(p.x+mean.x),.5f*(p.y+mean.y),.5f*(p.z+mean.z)};
        }
    }
}

void Renderer::upload(const Mesh& mesh,const Simulation* sim,const std::vector<float>* trim,
                      const std::vector<Vec3>* grain) {
    if(mesh.positions.empty() || mesh.triangles.empty()) return;
    vertices.resize(mesh.positions.size());
    for(size_t i=0;i<vertices.size();++i) {
        vertices[i]={mesh.positions[i],{},sim ? sim->stretch[i] : 0.f,
                     trim ? (*trim)[i] : 0.f,grain ? (*grain)[i] : sim ? sim->restPositions[i] : Vec3{}};
    }
    for(const auto& f:mesh.triangles) {
        auto& a=vertices[f[0]]; auto& b=vertices[f[1]]; auto& c=vertices[f[2]];
        const Vec3 ab=sub(b.p,a.p), ac=sub(c.p,a.p);
        const Vec3 normal=cross(ab,ac);
        if(!sim) {
            add(a.n,normal); add(b.n,normal); add(c.n,normal);
            continue;
        }
        const float area=length(normal);
        if(area<=1.e-10f) continue;
        const Vec3 bc=sub(c.p,b.p);
        const auto dot=[](Vec3 u,Vec3 v) { return u.x*v.x+u.y*v.y+u.z*v.z; };
        // Weight a cloth face by its corner angles. Large triangles at transitions
        // otherwise dominate the lighting of their smaller neighbors.
        const Vec3 unit{normal.x/area,normal.y/area,normal.z/area};
        const float angleA=std::atan2(area,dot(ab,ac));
        const float angleB=std::atan2(area,-dot(ab,bc));
        const float angleC=3.14159265f-angleA-angleB;
        add(a.n,{unit.x*angleA,unit.y*angleA,unit.z*angleA});
        add(b.n,{unit.x*angleB,unit.y*angleB,unit.z*angleB});
        add(c.n,{unit.x*angleC,unit.y*angleC,unit.z*angleC});
    }
    for(auto& v:vertices) {
        const float len=length(v.n);
        if(len>1.e-10f) v.n={v.n.x/len,v.n.y/len,v.n.z/len};
        else v.n={0,1,0};
    }
    glBufferData(GL_ARRAY_BUFFER,vertices.size()*sizeof(Vertex),vertices.data(),GL_STREAM_DRAW);
    static_assert(sizeof(std::array<int,3>)==3*sizeof(GLuint));
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,mesh.triangles.size()*sizeof(mesh.triangles[0]),mesh.triangles.data(),GL_STREAM_DRAW);
    glDrawElements(GL_TRIANGLES,static_cast<GLsizei>(mesh.triangles.size()*3),GL_UNSIGNED_INT,nullptr);
}

const std::vector<float>& Renderer::trimFor(const Simulation& sim) {
    const std::size_t trimIndex=sim.item*3+sim.size;
    if(trimIndex>=boundaries.size()) boundaries.resize(trimIndex+1);
    auto& trim=boundaries[trimIndex];
    if(trim.size()!=sim.cloth.positions.size()) {
        trim.assign(sim.restPositions.size(),.08f);
        std::map<std::pair<int,int>,int> counts;
        for(const auto& f:sim.cloth.triangles) {
            for(int i=0;i<3;++i) ++counts[std::minmax(f[i],f[(i+1)%3])];
        }
        for(const auto& entry:counts) {
            if(entry.second==1) {
                trim[entry.first.first]=0;
                trim[entry.first.second]=0;
            }
        }
        for(const auto& entry:counts) {
            auto [a,b]=entry.first;
            if(trim[a]==0 || trim[b]==0) {
                float distance=length(sub(sim.restPositions[a],sim.restPositions[b]));
                int far=trim[a]==0 ? b : a;
                trim[far]=std::min(distance,trim[far]);
            }
        }
    }
    return trim;
}

void Renderer::drawGarment(const Simulation& sim,const Mesh& cloth) {
    const auto& trim=trimFor(sim);
    const auto& item=items.at(sim.item);
    const std::string_view product=item.productId;
    const auto& material=sim.material();
    const bool racerback=product=="433735";
    const bool sweatshirt=item.cut==Cut::Sweatshirt;
    const float cut=sweatshirt ? 6.f : item.sleeved() ? 1.f : item.cut==Cut::Joggers ? 3.f : item.pants() ? 2.f :
                    item.cut==Cut::Skirt ? 4.f : racerback ? 5.f : 0.f;
    float hipRadiusOrCuff=0.f;
    if(item.pants()) hipRadiusOrCuff=std::abs(sim.restPositions[Simulation::trouserHipRow*Simulation::ringSize].x);
    if(sweatshirt) {
        // Match the tilted cuff opening in addSleeve so the band wraps the wrist evenly.
        const Vec3 cuff=sim.limbs().back().center;
        hipRadiusOrCuff=cuff.y-.5f*std::abs(cuff.x);
    }
    constexpr int lastRing=Simulation::panelRows*Simulation::ringSize;
    const float seamY=item.cut==Cut::Skirt ? sim.restPositions[lastRing].y :
                      racerback ? sim.restPositions[lastRing+3*Simulation::ringSize/4].y-.090f :
                      sim.restPositions.front().y;
    glUniform4f(tailoringLoc,cut,seamY,hipRadiusOrCuff,material.roughness);
    glUniform3f(colorLoc,item.color.x,item.color.y,item.color.z);
    Yarn yarn=material.yarn;
    if(product=="452112") yarn=Yarn::Twill; // The stretch-cotton Smart Ankle uses a fine twill face.
    if(product=="462318") yarn=Yarn::Plain; // Approximate the small dobby weave with a fine over-under pattern.
    glUniform4f(textileLoc,float(yarn),material.yarnCyclesPerMeter,material.yarnContrast,material.sheen);
    constexpr int frontCollar=lastRing+Simulation::ringSize/4;
    if(product=="488247" || product=="101540172") {
        const bool berkeley=product=="101540172";
        const float collarY=sim.restPositions[frontCollar].y;
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D,berkeley ? berkeleyPrint : shirtPrint);
        glActiveTexture(GL_TEXTURE0);
        if(berkeley) glUniform4f(printPlacementLoc,collarY-.105f,.33f,.22f,1.f);
        else glUniform4f(printPlacementLoc,collarY-.085f,.27f,.21f,0.f);
    } else glUniform4f(printPlacementLoc,0.f,0.f,0.f,0.f);
    upload(cloth,&sim,&trim);
}

void Renderer::draw(Target& t,int width,int height,const Mesh& body,float heightCm,
                    const Simulation* selected,const Simulation* other,Camera cam,bool heatmap,
                    const Hair* hair,bool grayBackdrop,float bob) {
    if(width<1 || height<1) return;
    auto prepareCloth=[&](const Simulation* sim,DisplayCloth& display)->Mesh* {
        if(!sim) return nullptr;
        Mesh& cloth=display.mesh;
        const int garmentSize=sim->item*3+sim->size;
        if(display.garmentSize!=garmentSize || cloth.positions.size()!=sim->cloth.positions.size() ||
           cloth.triangles.size()!=sim->cloth.triangles.size()) {
            cloth.triangles=sim->cloth.triangles;
            display.garmentSize=garmentSize;
        }
        cloth.positions=sim->cloth.positions;
        smoothCloth(cloth.positions,cloth.triangles,trimFor(*sim));
        if(cam.walking && items[sim->item].pants()) {
            const float hem=sim->limbs().back().center.y;
            if(hem<.20f) {
                // Retain the simulated cuff shape where it can rest on the instep.
                for(size_t i=0;i<cloth.positions.size();++i) {
                    const float weight=cloth_math::smoothBetween(hem+.12f,hem+.18f,sim->restPositions[i].y);
                    if(weight==1.f) continue;
                    const Vec3 p=sim->cloth.positions[i];
                    Vec3& shown=cloth.positions[i];
                    shown={cloth_math::blend(p.x,shown.x,weight),cloth_math::blend(p.y,shown.y,weight),
                           cloth_math::blend(p.z,shown.z,weight)};
                }
            }
        }
        return &cloth;
    };
    Mesh* selectedMesh=prepareCloth(selected,displayCloth[0]);
    Mesh* otherMesh=prepareCloth(other,displayCloth[1]);
    if(selectedMesh) separatePosedCloth(body,*selectedMesh,otherMesh);
    else if(otherMesh) separatePosedCloth(body,*otherMesh);
    GLState state;
    if(!t.framebuffer) {
        glGenFramebuffers(1,&t.framebuffer);
        glGenTextures(1,&t.texture);
    }
    glBindFramebuffer(GL_FRAMEBUFFER,t.framebuffer);
    if(width!=t.width || height!=t.height) {
        glBindTexture(GL_TEXTURE_2D,t.texture);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,width,height,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,t.texture,0);
        if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("Unable to allocate the studio render target");
        t.width=width; t.height=height;
    }
    glBindFramebuffer(GL_FRAMEBUFFER,studio);
    if(width!=studioWidth || height!=studioHeight) {
        GLint maxSamples=4;
        glGetIntegerv(GL_MAX_SAMPLES,&maxSamples);
        const int samples=std::min<int>((int64_t(width)*height>2000000) ? 4 : 8,maxSamples); // smooth cloth silhouettes even full-screen
        glBindRenderbuffer(GL_RENDERBUFFER,studioColor);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER,samples,GL_RGBA8,width,height);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_RENDERBUFFER,studioColor);
        glBindRenderbuffer(GL_RENDERBUFFER,studioDepth);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER,samples,GL_DEPTH_COMPONENT24,width,height);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,studioDepth);
        if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("Unable to allocate the multisampled studio framebuffer");
        studioWidth=width; studioHeight=height;
    }
    for(auto flag:GLState::flags) glDisable(flag);
    glDepthMask(GL_TRUE);
    const float depth=1;
    glBindTexture(GL_TEXTURE_2D,0);
    glBindFramebuffer(GL_FRAMEBUFFER,lightFramebuffer);
    glViewport(0,0,lightResolution,lightResolution);
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LESS);
    glUseProgram(depthProgram);
    glBindVertexArray(depthVao); glBindBuffer(GL_ARRAY_BUFFER,vbo);
    glClearBufferfv(GL_DEPTH,0,&depth);
    auto castShadow=[&](const Mesh& mesh) {
        glBufferData(GL_ARRAY_BUFFER,mesh.positions.size()*sizeof(Vec3),mesh.positions.data(),GL_STREAM_DRAW);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER,mesh.triangles.size()*sizeof(mesh.triangles[0]),mesh.triangles.data(),GL_STREAM_DRAW);
        glDrawElements(GL_TRIANGLES,static_cast<GLsizei>(3*mesh.triangles.size()),GL_UNSIGNED_INT,nullptr);
    };
    castShadow(body);
    if(hair) castShadow(hair->mesh);
    // Keep neighboring shadow samples from shadowing the same sloped cloth surface.
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(2.5f,0.f);
    if(otherMesh) castShadow(*otherMesh);
    if(selectedMesh) castShadow(*selectedMesh);
    glDisable(GL_POLYGON_OFFSET_FILL);

    glBindFramebuffer(GL_FRAMEBUFFER,studio); glBindTexture(GL_TEXTURE_2D,lightDepth);
    glViewport(0,0,width,height); glDisable(GL_DEPTH_TEST); glEnable(GL_MULTISAMPLE);
    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    glClearBufferfv(GL_DEPTH,0,&depth);
    glUseProgram(program); glBindVertexArray(backgroundVao);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D,shirtPrint);
    glActiveTexture(GL_TEXTURE0);
    float cy=std::cos(cam.yaw), sy=std::sin(cam.yaw), cp=std::cos(cam.pitch), sp=std::sin(cam.pitch);
    const float basis[]={cy,0,-sy, -sy*sp,cp,-cy*sp, sy*cp,sp,cy*cp};
    glUniformMatrix3fv(basisLoc,1,GL_FALSE,basis);
    glUniform3f(cameraLoc,sy*cp,sp,cy*cp);
    float zoom=std::clamp(cam.zoom,.55f,2.5f);
    float aspect=float(width)/height;
    float bodyHeight=heightCm*.01f;
    // Keep each contact shadow beneath its sole as the figure orbits.
    float left[]={1.f,1.f}, right[]={-1.f,-1.f}, bottom[]={1.f,1.f}, top[]={-1.f,-1.f};
    float sole[]={0.f,0.f};
    if(grayBackdrop) {
        sole[0]=sole[1]=bodyHeight;
        for(Vec3 p:body.positions) sole[p.x>0]=std::min(sole[p.x>0],p.y);
    }
    for(Vec3 p:body.positions) if(p.y<sole[p.x>0]+bodyHeight*.006f) {
        const int i=p.x>0;
        float u=cy*p.x-sy*p.z, v=-sp*(sy*p.x+cy*p.z);
        left[i]=std::min(left[i],u); right[i]=std::max(right[i],u);
        bottom[i]=std::min(bottom[i],v); top[i]=std::max(top[i],v);
    }
    float shadows[2][4];
    for(int i=0;i<2;++i) {
        shadows[i][0]=left[i]<=right[i] ? (left[i]+right[i])*.5f : 100.f;
        shadows[i][1]=(bottom[i]+top[i])*.5f;
        shadows[i][2]=std::max(.025f,(right[i]-left[i])*.48f);
        shadows[i][3]=std::max(.008f,(top[i]-bottom[i])*.48f);
    }
    glUniform4fv(footLoc,2,&shadows[0][0]);
    const float fullViewHeight=maximumBody.height*.01f;
    float scaleY=std::max(fullViewHeight*.55f,.50f/aspect)/zoom;
    const Simulation* subject=selected ? selected : other;
    float upperFocus=.50f;
    if(subject) upperFocus=items.at(subject->item).bottom() ? .45f : .69f;
    const float fullViewCenter=fullViewHeight*.5f;
    float focus=fullViewCenter+(bodyHeight*upperFocus-fullViewCenter)*std::clamp(zoom-1.f,0.f,1.f);
    if(cam.productView && subject && !subject->cloth.positions.empty()){
        auto bounds=std::minmax_element(subject->cloth.positions.begin(),subject->cloth.positions.end(),
                                         [](Vec3 a,Vec3 b){return a.y<b.y;});
        float bottom=bounds.first->y, top=bounds.second->y;
        if(!items.at(subject->item).bottom()){
            for(Vec3 p:body.positions) top=std::max(top,p.y);
        }
        focus=.5f*(top+bottom);
        scaleY=std::max(.34f/aspect,(top-bottom)*.55f+.015f);
    }
    glUniform2f(scaleLoc,scaleY*aspect,scaleY);
    glUniform1f(focusLoc,focus);
    glUniform1i(modeLoc,0);
    glUniform1i(grayBackdropLoc,grayBackdrop);
    glDrawArrays(GL_TRIANGLES,0,3);
    if(bob!=0) glUniform1f(focusLoc,focus-bob);
    glBindVertexArray(vao); glBindBuffer(GL_ARRAY_BUFFER,vbo);
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL);
    glUniform1i(modeLoc,1);
    // Wireframe applies to the body and cloth only; the backdrop and shadow map stay filled.
    if(cam.wireframe) glPolygonMode(GL_FRONT_AND_BACK,GL_LINE);
    upload(body,nullptr,nullptr);
    if(hair) {
        glUniform1i(modeLoc,5);
        upload(hair->mesh,nullptr,nullptr,&hair->strand);
    }

    glUniform1i(modeLoc,heatmap ? 3 : 2);
    if(otherMesh) drawGarment(*other,*otherMesh);
    if(selectedMesh) drawGarment(*selected,*selectedMesh);
    glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,t.framebuffer);
    glBlitFramebuffer(0,0,width,height,0,0,width,height,GL_COLOR_BUFFER_BIT,GL_NEAREST);
}
}
