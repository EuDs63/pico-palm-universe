#pragma once
namespace satellites {
constexpr const char* common=R"(#version 300 es
precision highp float;
precision highp int;
uniform mat4 vp;
uniform vec3 origin,axisX,axisY,light,tint,planet,head;
uniform float time,variation,fade,speed;
uniform int mode;
)";
constexpr const char* vertex=R"(
out vec2 uv;
out vec3 pos,normal,body;
float random(float n){
    vec3 v=fract(vec3(n)*vec3(.1031,.11369,.13787));
    v+=dot(v,v.yzx+19.19);
    return fract((v.x+v.y)*v.z);
}
void main(){
    gl_PointSize=1.;
    normal=body=vec3(0.);
    if(mode==6){
        // Sparse metre-scale parallax cues. Each speck stays at a fixed
        // orbital radius even while the destination frame moves.
        float k=float(gl_VertexID)+variation;
        float dist=16.3+random(k*1.32)*21.;
        float a=random(k)*6.2831853+time*.17/dist;
        float lift=random(k*3.14)-.5;
        pos=planet+dist*(axisX*sin(a)-axisY*cos(a));
        pos.y+=lift*abs(lift)*49.+1.4*sin(a*2.);
        vec4 clip=vp*vec4(pos,1.);
        gl_Position=clip;
        float d=length(pos-head);
        float grain=random(k*7.152);
        float size=(5.+grain*grain*42.)/max(.6,d);
        gl_PointSize=clamp(size,1.4,12.);
        float opacity=smoothstep(.42,1.4,d)*(1.-smoothstep(14.,31.,d));
        uv=vec2(opacity*min(1.,size*.61)*(.49+.22*speed),grain);
        return;
    }
    if(mode>=4){
        // Unprojected globe geometry preserves true parallax and occlusion
        // when the pilot crosses a moon's orbital plane.
        int steps=mode==4?40:16;
        int cell=gl_VertexID/6, corner=gl_VertexID%6;
        vec2 st=vec2(float(cell%steps),float(cell/steps));
        st.x+=corner==1||corner==2||corner==4?1.:0.;
        st.y+=corner==2||corner==4||corner==5?1.:0.;
        st=st*6.283185307/float(steps);
        float latitude=st.y-1.570796327;
        body=vec3(cos(st.x)*cos(latitude),sin(latitude),-sin(st.x)*cos(latitude));
        vec3 axisZ=cross(axisX,normalize(axisY));
        normal=axisX*body.x+axisY*body.y*(dot(axisX,axisX)/dot(axisY,axisY))+axisZ*body.z;
        float scale=1.;
        if(mode==5){
            scale+=.11*sin(4.*body.x+variation)*cos(5.*body.y)
                 +.066*sin(dot(body,vec3(5.,-7.,4.))+variation);
        }
        pos=origin+scale*(axisX*body.x+axisY*body.y+axisZ*body.z);
        uv=vec2(0.);
        gl_Position=vp*vec4(pos,1.);
        return;
    }
    vec2 local;
    if(mode<2){
        float angle=float(gl_VertexID/2)*.0245436926;
        float t=float(gl_VertexID&1);
        vec2 dir=vec2(cos(angle),sin(angle));
        local=dir*(mode==0?mix(.994,1.155,t):mix(1.29,1.72,t));
        uv=vec2(angle,t);
    }else{
        local=vec2(float(gl_VertexID&1),float(gl_VertexID/2))*2.-1.;
        uv=local;
    }
    pos=origin+axisX*local.x+axisY*local.y;
    gl_Position=vp*vec4(pos,1.);
}
)";
constexpr const char* fragment=R"(
in vec2 uv;
in vec3 pos,normal,body;
out vec4 color;
float hash(vec2 p){
    vec3 q=fract(p.xyx*vec3(.1031,.11369,.13787));
    q+=dot(q,q.yzx+19.19);
    return fract((q.x+q.y)*q.z);
}
float noise(vec2 p){
    vec2 i=floor(p),f=fract(p);
    f=f*f*(3.-2.*f);
    return mix(mix(hash(i),hash(i+vec2(1,0)),f.x),
               mix(hash(i+vec2(0,1)),hash(i+1.),f.x),f.y);
}
float line(float d,float width){
    return 1.-smoothstep(0.,width,abs(d));
}
float eclipse(){
    vec3 delta=pos-planet;
    if(dot(delta,light)>0.)return 1.;
    return smoothstep(14.65,15.45,length(cross(delta,light)));
}
void main(){
    if(mode==0){
        // Limb geometry follows the tangent cone for each eye.
        float day=smoothstep(-.44,.84,dot(normalize(pos-planet),light));
        float height=max(0.,uv.y-.0373);
        float flicker=.95+.05*sin(uv.x*17.+time*.73);
        float glow=exp2(-8.*height)*.31+exp2(-56.*height)*.60;
        color=vec4(tint*glow*flicker*(.17+.83*day),0.);
    }else if(mode==1){
        float vis=eclipse();
        float t=uv.y;
        float d=line(t-.18,.016)*.56+line(t-.27,.036)*.23+
                line(t-.71,.014)*.59+line(t-.77,.007)*.28+
                line(t-.92,.023)*.44+line(t-.56,.41)*.045;
        float arc=.82+.18*sin(uv.x*9.-time*.047);
        float a=d*arc*(.16+.84*vis)*variation*smoothstep(.55,2.8,length(pos-head));
        color=vec4(tint*a,a*.45);
    }else if(mode==2){
        float r=length(uv);
        float core=1.-smoothstep(.060,.076,r);
        float rays=exp2(-abs(uv.y)*76.-abs(uv.x)*4.)*.34;
        rays+=exp2(-abs(uv.x)*115.-abs(uv.y)*10.)*.18;
        float halo=exp2(-r*16.)*1.1+exp2(-r*4.)*.29+rays;
        color=vec4(vec3(1.,.99,.91)*core+tint*halo*(1.-smoothstep(.64,1.,r)),0.);
    }else if(mode==3){
        // Incandescent fissures through a convecting veil of sulphur clouds.
        vec2 p=uv;
        float haze=noise(p*4.+vec2(variation,-time*.19));
        float r=length(p);
        float seam=p.y+(noise(vec2(p.x*5.+variation,time*.12))-.5)*.39;
        float glow=exp2(-r*5.)*(.28+haze*.72);
        float lava=exp2(-abs(seam)*72.-abs(p.x)*6.)*(.4+haze);
        color=vec4((glow*tint+lava*vec3(1.,.65,.17))*(1.-smoothstep(.62,1.,r)),0.);
    }else if(mode==6){
        vec2 q=gl_PointCoord*2.-1.;
        float a=(1.-smoothstep(.05,1.,dot(q,q)))*uv.x;
        float glint=smoothstep(.82,.99,uv.y)*(.5+.5*sin(time*1.5+uv.y*64.));
        color=vec4(tint*(.18+eclipse()*(.65+glint))*a,a*.62);
    }else{
        // Body-fixed relief, with warm sulfur fields and dark seams on ice.
        vec3 local=normalize(body);
        vec2 st=(local.xy+local.z*vec2(.48,-.63))*4.2+variation;
        float b=noise(st);
        float ridges=noise(st*3.4+.42*b);
        float relief=.56*b+.29*ridges+.15*noise(st*10.2);
        vec3 n=normalize(normal);
        vec3 px=dFdx(pos),py=dFdy(pos);
        vec3 r1=cross(py,n),r2=cross(n,px);
        float det=dot(px,r1);
        vec3 g=r1*dFdx(relief)+r2*dFdy(relief);
        float depth=length(axisX)*(mode==5?.047:.023);
        if(mode==5)n=normalize(mix(n,normalize(cross(px,py)),.56));
        n=normalize(n-depth*sign(det)*g/max(1e-9,abs(det)));
        float sun=max(.0,dot(n,light))*eclipse();
        vec3 base=tint*(.38+1.03*relief);
        if(mode==4 && variation==1.)base*=mix(vec3(.59,.29,.14),vec3(1.21,1.06,.8),smoothstep(.27,.6,relief));
        if(mode==4 && variation==2.)base*=1.-.47*line(b+.095*ridges-.55,.035);
        float rim=pow(1.-clamp(dot(n,normalize(head-pos)),0.,1.),3.);
        vec3 reflected=vec3(.082,.116,.17)*(.45+.55*max(0.,dot(n,normalize(planet-pos))));
        vec3 c=base*(.10+sun)+reflected+rim*tint*(.09+sun*.32);
        color=vec4(c*fade,fade);
    }
}
)";
}
