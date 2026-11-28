// Classic fixed-function emulation. Constants mirror RP11/FixedFunction.h.
struct Stage { uint4 color, alpha, coord; };
struct Light { float4 positionType, directionRange, diffuse, specular, ambient, attenuation, spot; };
cbuffer DrawConstants : register(b0) {
 row_major float4x4 World, View, Projection, NormalView;
 row_major float4x4 Bones[256], TextureMatrix[2];
 float4 Viewport, MaterialDiffuse, MaterialAmbient, MaterialSpecular, MaterialEmissive;
 float4 MaterialParams, GlobalAmbient, FogColor, FogParams, TextureFactor;
 uint4 Sources, Options, Blend, AlphaTest;
 float4 WorldEnvironment[4], WorldCamera[3];
 float4 ShadowUvDepth[3][3], ShadowCenter, ShadowDirection, ShadowRadii;
 float4 ProbeCenterRadius, ProbeWeight, PlanetMaterial;
 Stage Stages[2]; Light Lights[64];
 uint NebulaEffectLayers, NebulaPadding; float2 NebulaInverseTarget;
 float4 NebulaAsteroidFade[8], NebulaAsteroidVeil[8];
};
struct Input {
 float4 position:POSITION;
#if HAS_NORMAL
 float3 normal:NORMAL;
#endif
#if WEIGHTS
#if WEIGHTS == 1
 float weights:BLENDWEIGHT;
#elif WEIGHTS == 2
 float2 weights:BLENDWEIGHT;
#elif WEIGHTS == 3
 float3 weights:BLENDWEIGHT;
#else
 float4 weights:BLENDWEIGHT;
#endif
#endif
#if HAS_INDICES
 uint4 indices:BLENDINDICES;
#endif
#if HAS_DIFFUSE
 float4 diffuse:COLOR0;
#endif
#if HAS_SPECULAR
 float4 specular:COLOR1;
#endif
#if TEXCOUNT > 0
 float4 uv0:TEXCOORD0;
#endif
#if TEXCOUNT > 1
 float4 uv1:TEXCOORD1;
#endif
};
struct Varying {
 float4 position:SV_Position;
 float4 color:COLOR0; float4 specular:COLOR1;
 float4 uv0:TEXCOORD0;float4 uv1:TEXCOORD1;
 float fog:TEXCOORD2; float eyeDepth:TEXCOORD3;
#if LIGHTING && HAS_NORMAL
 float3 eye:TEXCOORD4; float3 normal:TEXCOORD5;
 float4 sourceDiffuse:TEXCOORD6; float4 sourceSpecular:TEXCOORD7;
#endif
};
float3 SrgbToLinear(float3 c) {
 c=max(0,c);
 return lerp(c/12.92,pow((c+0.055)/1.055,2.4),step(0.04045,c));
}
float3 LinearToSrgb(float3 c) {
 c=max(0,c);
 return lerp(12.92*c,1.055*pow(c,1.0/2.4)-0.055,step(0.0031308,c));
}
float3 SafeNormal(float3 n) {return n*rsqrt(max(dot(n,n),1e-20));}
float4 MaterialSource(uint source,float4 material,float4 diffuse,float4 specular) {
 if(MaterialParams.w==0)return material;
#if HAS_DIFFUSE
 if(source==1)return diffuse;
#endif
#if HAS_SPECULAR
 if(source==2)return specular;
#endif
 return material;
}
float FogFactor(uint mode,float distance) {
 if(mode==1)return saturate(exp(-FogParams.z*distance));
 if(mode==2){float d=FogParams.z*distance;return saturate(exp(-d*d));}
 if(mode==3)return saturate((FogParams.y-distance)/max(FogParams.y-FogParams.x,1e-20));
 return 1;
}
float4 Coordinates(uint stage,Input v,float3 position,float3 normal) {
 uint index=Stages[stage].coord.x;uint generation=index>>16;
 float4 uv=float4(0,0,0,1);
#if TEXCOUNT > 0
 if((index&65535)==0)uv=v.uv0;
#endif
#if TEXCOUNT > 1
 if((index&65535)==1)uv=v.uv1;
#endif
 if(generation==1)uv=float4(normal,1);
 if(generation==2)uv=float4(position,1);
 if(generation==3)uv=float4(reflect(SafeNormal(position),SafeNormal(normal)),1);
 if(Stages[stage].coord.y!=0)uv=mul(uv,TextureMatrix[stage]);
 return uv;
}
Varying VSMain(Input v) {
 Varying o=(Varying)0;
 float4 diffuse=1,specular=0;
#if HAS_DIFFUSE
 diffuse=v.diffuse.bgra;
#endif
#if HAS_SPECULAR
 specular=v.specular.bgra;
#endif
 float3 normal=float3(0,0,0);
#if HAS_NORMAL
 normal=v.normal;
#endif
 float4 eye;
#if TRANSFORMED
 float w=1.0/v.position.w;
 o.position=float4(((v.position.x-Viewport.x+.5)*2/Viewport.z-1)*w,
                   (1-(v.position.y-Viewport.y+.5)*2/Viewport.w)*w,v.position.z*w,w);
 eye=float4(0,0,w,1);
#else
 float4 world;
#if SKINNING && WEIGHTS
 float weights[5]={0,0,0,0,0};
#if WEIGHTS == 1
 weights[0]=v.weights;
#else
 [unroll]for(uint j=0;j<WEIGHTS;++j)weights[j]=v.weights[j];
#endif
 float total=0;[unroll]for(uint j=0;j<WEIGHTS;++j)total+=weights[j];
 weights[WEIGHTS]=1-total;
 world=0;float3 blendedNormal=0;
 [unroll]for(uint j=0;j<=WEIGHTS;++j) {
  uint bone=j;
#if HAS_INDICES
  if(Blend.y!=0)bone=v.indices[min(j,3)];
#endif
  world+=mul(float4(v.position.xyz,1),Bones[bone])*weights[j];
  blendedNormal+=mul(float4(normal,0),Bones[bone]).xyz*weights[j];
 }
 normal=mul(float4(blendedNormal,0),View).xyz;
#else
 world=mul(float4(v.position.xyz,1),World);
 normal=mul(float4(normal,0),NormalView).xyz;
#endif
 eye=mul(world,View);
 o.position=mul(eye,Projection);
 o.position.xy+=float2(1/Viewport.z,-1/Viewport.w)*o.position.w;
#endif
 if(MaterialParams.z!=0)normal=SafeNormal(normal);
#if LIGHTING && HAS_NORMAL
 o.eye=eye.xyz;
 o.normal=normal;
 o.sourceDiffuse=diffuse;
 o.sourceSpecular=specular;
#endif
#if LIGHTING
 float4 md=MaterialSource(Sources.x,MaterialDiffuse,diffuse,specular);
 float4 ma=MaterialSource(Sources.y,MaterialAmbient,diffuse,specular);
 float4 ms=MaterialSource(Sources.z,MaterialSpecular,diffuse,specular);
 float4 me=MaterialSource(Sources.w,MaterialEmissive,diffuse,specular);
 float3 lit=me.rgb+ma.rgb*GlobalAmbient.rgb,shine=0;
 [loop]for(uint i=0;i<Options.x;++i) {
  Light l=Lights[i];float3 direction=-SafeNormal(l.directionRange.xyz);float attenuation=1;
  if(l.positionType.w!=3) {
   float3 delta=l.positionType.xyz-eye.xyz;float distance=length(delta);
   direction=delta/max(distance,1e-10);
   attenuation=distance>l.directionRange.w?0:1/max(dot(l.attenuation.xyz,float3(1,distance,distance*distance)),1e-20);
   if(l.positionType.w==2) {
    float rho=dot(-direction,SafeNormal(l.directionRange.xyz));
    float spot=rho>=l.spot.x?1:(rho<=l.spot.y?0:pow(saturate((rho-l.spot.y)/max(l.spot.x-l.spot.y,1e-20)),l.attenuation.w));
    attenuation*=spot;
   }
  }
  float ndl=max(dot(normal,direction),0);
  lit+=attenuation*(ma.rgb*l.ambient.rgb+md.rgb*l.diffuse.rgb*ndl);
  if(Options.y!=0 && ndl>0) {
   float3 viewer=MaterialParams.y!=0?SafeNormal(-eye.xyz):float3(0,0,-1);
   float3 halfway=SafeNormal(direction+viewer);
   shine+=attenuation*ms.rgb*l.specular.rgb*pow(max(dot(normal,halfway),0),MaterialParams.x);
  }
 }
 diffuse=float4(saturate(lit),md.a);specular=float4(saturate(shine),specular.a);
#endif
 o.color=diffuse;o.specular=specular;
 o.uv0=Coordinates(0,v,eye.xyz,normal);o.uv1=Coordinates(1,v,eye.xyz,normal);
 o.eyeDepth=eye.z;
#if FOG
#if TRANSFORMED
 o.fog=specular.a;
#else
 o.fog=Options.z!=0?FogFactor(Options.z,FogParams.w!=0?length(eye.xyz):eye.z):specular.a;
#endif
#else
 o.fog=1;
#endif
 return o;
}
#if CUBE0
 TextureCube Image0:register(t0);
#else
 Texture2D Image0:register(t0);
#endif
#if CUBE1
 TextureCube Image1:register(t1);
#else
 Texture2D Image1:register(t1);
#endif
SamplerState Sampler0:register(s0);SamplerState Sampler1:register(s1);
Texture2D NormalMap:register(t2), SurfaceMap:register(t3), EmissiveMap:register(t4);
Texture2D<float> WorldExposure:register(t5);
TextureCube<float4> SystemSky:register(t6);
Texture2DArray<float> SunShadow:register(t7);
TextureCube<float4> LocalProbe:register(t8);
Texture2D<float> AtmosphereLut:register(t9);
Texture2DArray<float2> NebulaEffectRange:register(t10);
Texture2DArray<float4> NebulaEffectDepth:register(t11);
Texture2DArray<float4> NebulaEffectRadiance:register(t12);
SamplerComparisonState ShadowCompare:register(s2);
SamplerState RadianceSampler:register(s3);
float4 Arg(uint arg,float4 current,float4 diffuse,float4 tex,float4 specular) {
 float4 v=diffuse;
 switch(arg&15){case 1:v=current;break;case 2:v=tex;break;case 3:v=TextureFactor;break;case 4:v=specular;break;}
 if(arg&32)v=v.aaaa;if(arg&16)v=1-v;return v;
}
float4 Op(uint op,float4 a,float4 b,float4 current,float4 diffuse,float4 tex) {
 switch(op) {
 case 1:return current;case 2:return a;case 3:return b;case 4:return a*b;
 case 5:return saturate(2*a*b);case 6:return saturate(4*a*b);case 7:return saturate(a+b);
 case 8:return saturate(a+b-.5);case 9:return saturate(2*(a+b-.5));case 10:return a-b;
 case 11:return a+b-a*b;case 12:return lerp(b,a,diffuse.a);case 13:return lerp(b,a,tex.a);
 case 14:return lerp(b,a,TextureFactor.a);case 15:return a+b*(1-tex.a);case 16:return lerp(b,a,current.a);
 default:return current;
 }
}
float4 Combine(uint stage,float4 current,float4 diffuse,float4 tex,float4 specular) {
 Stage s=Stages[stage];
 if(s.color.x==1)return current;
 float4 c=Op(s.color.x,Arg(s.color.y,current,diffuse,tex,specular),Arg(s.color.z,current,diffuse,tex,specular),current,diffuse,tex);
 c.a=Op(s.alpha.x,Arg(s.alpha.y,current,diffuse,tex,specular),Arg(s.alpha.z,current,diffuse,tex,specular),current,diffuse,tex).a;
 return saturate(c);
}
float4 ProjectUv(float4 uv,uint flags) {
 if(flags&256) {uint count=flags&15;float q=count==2?uv.y:(count==3?uv.z:uv.w);uv/=abs(q)>1e-20?q:1;}
 return uv;
}
#if LIGHTING && HAS_NORMAL
float3 MappedNormal(float3 n, float3 eye, float2 uv) {
 float3 dx=ddx(eye),dy=ddy(eye);
 float2 ux=ddx(uv),uy=ddy(uv);
 float determinant=ux.x*uy.y-ux.y*uy.x;
 if(abs(determinant)<1e-12)return n;
 float3 t=(dx*uy.y-dy*ux.y)*sign(determinant);
 t=SafeNormal(t-n*dot(t,n));
 float3 v=(dy*ux.x-dx*uy.x)*sign(determinant);
 float3 b=cross(n,t)*sign(dot(cross(n,t),v));
 float2 mapped=NormalMap.Sample(Sampler0,uv).rg*2-1;
 return SafeNormal(t*mapped.x+b*mapped.y+n*sqrt(saturate(1-dot(mapped,mapped))));
}
float3 IndirectRadiance(float3 viewDirection, float filter) {
 float3 worldDirection=mul(View,float4(viewDirection,0)).xyz;
 float3 directional=WorldEnvironment[1].rgb*worldDirection.x+
                    WorldEnvironment[2].rgb*worldDirection.y+
                    WorldEnvironment[3].rgb*worldDirection.z;
 return max(0,WorldEnvironment[0].rgb+filter*directional);
}
float3 EyeToWorld(float3 v) {
 return float3(dot(WorldCamera[0].xyz,v),dot(WorldCamera[1].xyz,v),dot(WorldCamera[2].xyz,v));
}
float3 SkyDirection(float3 eyeDirection) {
 return EyeToWorld(eyeDirection)*float3(1,1,-1);
}
float CascadeShadow(float3 worldOffset, uint cascade) {
 float4 p=float4(worldOffset,1);
 float3 t=float3(dot(p,ShadowUvDepth[cascade][0]),dot(p,ShadowUvDepth[cascade][1]),
                 dot(p,ShadowUvDepth[cascade][2]));
 if(any(t<0)||any(t>1))return 1;
 float offset=0.55*ShadowRadii.w;
 float depth=t.z-0.25*ShadowRadii.w;
 float visible=0;
 [unroll] for(int y=-1;y<=1;y+=2)
  [unroll] for(int x=-1;x<=1;x+=2)
   visible+=SunShadow.SampleCmpLevelZero(ShadowCompare,float3(t.xy+offset*float2(x,y)+0.5*ShadowRadii.w,cascade),depth);
 return visible*0.25;
}
float SunVisibility(float3 eyePosition) {
 float3 worldOffset=EyeToWorld(eyePosition);
 float d=length(worldOffset-ShadowCenter.xyz);
 if(d>=ShadowRadii.z)return 1;
 uint cascade=d<ShadowRadii.x?0:(d<ShadowRadii.y?1:2);
 float visible=CascadeShadow(worldOffset,cascade);
 float blend=smoothstep(0.85*ShadowRadii[cascade],ShadowRadii[cascade],d);
 if(blend>0)visible=lerp(visible,cascade<2?CascadeShadow(worldOffset,min(cascade+1,2)):1,blend);
 return visible;
}
// Derive shallow relief from the existing rock texture, with a bounded
// slope so distant texels and nearly edge-on triangles stay stable.
float3 RockNormal(float3 n, float3 position, float3 base)
{
 float3 dx=ddx(position),dy=ddy(position);
 float3 alongX=cross(dy,n),alongY=cross(n,dx);
 float area=dot(dx,alongX);
 float height=dot(sqrt(max(base,0)),float3(0.2126,0.7152,0.0722));
 float3 slope=(ddx(height)*alongX+ddy(height)*alongY)*sign(area)/max(abs(area),1e-5);
 return SafeNormal(n-clamp(slope*0.85,-0.22,0.22));
}

float3 ShadeWorld(float3 base, Varying v, float2 uv) {
 float3 n=SafeNormal(v.normal);
 bool hasMaps=(Blend.w&4)!=0;
 if(hasMaps)n=MappedNormal(n,v.eye,uv);
 bool rock=(Blend.w&128)!=0;
 if(rock && !hasMaps)n=RockNormal(n,v.eye,base);
 float3 eye=SafeNormal(-v.eye);
 float nv=max(dot(n,eye),0.001);
 float roughness=sqrt(2/max(2,MaterialParams.x+2));
 float metal=0;
 if(hasMaps) {
  float2 surface=SurfaceMap.Sample(Sampler0,uv).rg;
  metal=surface.r;
  roughness=surface.g;
 }
 if(rock) {
  metal=0;
  roughness=0.89;
 }
 float3 dx=ddx(n),dy=ddy(n);
 roughness=clamp(sqrt(roughness*roughness+min(0.20,0.25*(dot(dx,dx)+dot(dy,dy)))),0.12,1);
 float3 f0=lerp(rock?0.026:0.04,base,metal);
 float3 diffuse=base*(1-metal);
 float3 ambient=SrgbToLinear(MaterialSource(Sources.y,MaterialAmbient,v.sourceDiffuse,v.sourceSpecular).rgb);
 float3 emissive=SrgbToLinear(MaterialSource(Sources.w,MaterialEmissive,v.sourceDiffuse,v.sourceSpecular).rgb);
 if(hasMaps)emissive+=EmissiveMap.Sample(Sampler0,uv).rgb;
 // The legacy ambient setting is a light intensity, rather than a surface color.
 // Keep its contribution restrained so the sun and planet lights set local contrast.
 float3 result=emissive+diffuse*ambient*(GlobalAmbient.rgb*0.75);
 float gloss=1-roughness;
 float3 reflectionDirection=reflect(-eye,n);
 float3 indirectDiffuse, indirectSpecular;
 if((Blend.w&8)!=0) {
  float3 sky=SystemSky.SampleLevel(RadianceSampler,SkyDirection(n),6).rgb;
  float3 reflected=SystemSky.SampleLevel(RadianceSampler,SkyDirection(reflectionDirection),roughness*7).rgb;
  indirectDiffuse=clamp(0.12*sky,0.012,0.045);
  indirectSpecular=min(0.45*reflected,0.20);
 } else {
  indirectDiffuse=IndirectRadiance(n,2.0/3.0);
  indirectSpecular=IndirectRadiance(reflectionDirection,gloss*gloss);
 }
 if((Blend.w&32)!=0) {
  float d=length(EyeToWorld(v.eye)-ProbeCenterRadius.xyz)/ProbeCenterRadius.w;
  float weight=ProbeWeight.x*(1-smoothstep(0.35,1,d));
  float3 local=LocalProbe.SampleLevel(RadianceSampler,SkyDirection(reflectionDirection),roughness*6).rgb;
  indirectSpecular=lerp(indirectSpecular,min(0.56*local,0.25),weight);
 }
 result+=diffuse*indirectDiffuse*(rock?1.28:1.0)+f0*indirectSpecular;
 float visibility=(Blend.w&16)!=0?SunVisibility(v.eye):1;
 float a2=roughness*roughness*roughness*roughness;
 float k=(roughness+1)*(roughness+1)/8;
 [loop] for(uint i=0;i<Options.x;++i) {
  Light l=Lights[i];
  float3 light=-SafeNormal(l.directionRange.xyz);
  float attenuation=1;
  if(l.positionType.w!=3) {
   float3 delta=l.positionType.xyz-v.eye;
   float distance=length(delta);
   light=delta/max(distance,1e-10);
   attenuation=distance>l.directionRange.w?0:1/max(dot(l.attenuation.xyz,float3(1,distance,distance*distance)),1e-20);
   if(l.positionType.w==2) {
    float rho=dot(-light,SafeNormal(l.directionRange.xyz));
    attenuation*=rho>=l.spot.x?1:(rho<=l.spot.y?0:pow(saturate((rho-l.spot.y)/max(l.spot.x-l.spot.y,1e-20)),l.attenuation.w));
   }
  }
  float nl=saturate(dot(n,light));
  float3 halfway=SafeNormal(light+eye);
  float nh=saturate(dot(n,halfway));
  float vh=saturate(dot(eye,halfway));
  float term=nh*nh*(a2-1)+1;
  float distribution=a2/max(term*term,1e-6);
  float geometry=(nv/(nv*(1-k)+k))*(nl/max(nl*(1-k)+k,1e-6));
  float3 fresnel=f0+(1-f0)*pow(1-vh,5);
  float3 spec=distribution*geometry*fresnel/max(4*nv*nl,0.001);
  float sunWeight=(Blend.w&16)!=0 && l.positionType.w==3 &&
                  dot(EyeToWorld(light),ShadowDirection.xyz)>0.9 ? visibility : 1;
  float directGain = (Blend.w&64)!=0 && l.positionType.w == 3 ? 3.25 : 1.0;
  result+=attenuation*(diffuse*ambient*SrgbToLinear(l.ambient.rgb)+
                       directGain*sunWeight*nl*((1-fresnel)*diffuse*SrgbToLinear(l.diffuse.rgb)+
                           spec*SrgbToLinear(l.specular.rgb)));
 }
 return result;
}
#endif
float GasLongitude(float latitude)
{
 float v=saturate(latitude);
 float phase=6.2831853*PlanetMaterial.z;
 return .014*sin(phase+25*v)*sin(3.14159265*v);
}

#if LIGHTING && HAS_NORMAL
float4 ShadePlanetAtmosphere(float4 base,Varying v)
{
 float3 normal=normalize(v.normal);
 float3 eye=normalize(-v.eye);
 float3 sun=normal;
 float strongest=0;
 [loop] for(uint i=0;i<Options.x;++i) {
  if(Lights[i].positionType.w!=3)continue;
  float energy=dot(Lights[i].diffuse.rgb,float3(.2126,.7152,.0722));
  if(energy>strongest) {
   strongest=energy;
   sun=normalize(-Lights[i].directionRange.xyz);
  }
 }
 float mu=dot(normal,sun);
 float optical=AtmosphereLut.SampleLevel(RadianceSampler,float2(saturate(dot(normal,eye)),mu*.5+.5),0);
 float scatteringAngle=dot(eye,sun);
 float phase=.75*(1+scatteringAngle*scatteringAngle);
 float3 tint=max(SrgbToLinear(MaterialDiffuse.rgb),SrgbToLinear(base.rgb));
 base.rgb=LinearToSrgb(tint*(.20+phase*optical));
 base.a=saturate(base.a*(.25+2.5*optical));
 return base;
}
#endif

#if NEBULA_EFFECTS
float EffectOpticalDepth(int2 texel, uint layer, float viewZ)
{
 float2 bounds=NebulaEffectRange.Load(int4(texel,layer,0));
 if(bounds.y<=bounds.x || viewZ<=bounds.x)return 0;
 float span=bounds.y-bounds.x;
 // Match the close profile samples written by MarchVolume, in view metres.
 float3 stops=min(span*float3(.03125,.125,.5),float3(100,500,2000));
 float t=min(viewZ-bounds.x,span);
 float4 optical=NebulaEffectDepth.Load(int4(texel,layer,0));
 if(t<stops.x)return optical.x*t/stops.x;
 if(t<stops.y)return lerp(optical.x,optical.y,(t-stops.x)/(stops.y-stops.x));
 if(t<stops.z)return lerp(optical.y,optical.z,(t-stops.y)/(stops.z-stops.y));
 return lerp(optical.z,optical.w,(t-stops.z)/(span-stops.z));
}

float EffectTransmittance(Varying v)
{
 uint width,height,layers;
 NebulaEffectRange.GetDimensions(width,height,layers);
 float2 low=v.position.xy*NebulaInverseTarget*float2(width,height)-.5;
 int2 lo=(int2)floor(low);
 int2 hi=lo+1;
 float2 f=frac(low);
 int2 last=int2(width,height)-1;
 lo=clamp(lo,0,last);
 hi=clamp(hi,0,last);
 float optical=0;
 [loop]for(uint layer=0;layer<NebulaEffectLayers;++layer) {
  float nearTop=EffectOpticalDepth(lo,layer,v.eyeDepth);
  float farTop=EffectOpticalDepth(int2(hi.x,lo.y),layer,v.eyeDepth);
  float nearBottom=EffectOpticalDepth(int2(lo.x,hi.y),layer,v.eyeDepth);
  float farBottom=EffectOpticalDepth(hi,layer,v.eyeDepth);
  optical+=lerp(lerp(nearTop,farTop,f.x),lerp(nearBottom,farBottom,f.x),f.y);
 }
 return exp(-optical);
}

float3 FogFadingAsteroid(float3 encoded, Varying v)
{
 uint width,height,layers;
 NebulaEffectRange.GetDimensions(width,height,layers);
 float2 uv=v.position.xy*NebulaInverseTarget;
 int2 texel=min(int2(uv*float2(width,height)),int2(width,height)-1);
 float3 surface=SrgbToLinear(encoded);
 [loop]for(uint layer=0;layer<NebulaEffectLayers;++layer) {
  float transmittance=exp(-EffectOpticalDepth(texel,layer,v.eyeDepth));
  float4 medium=NebulaEffectRadiance.SampleLevel(RadianceSampler,float3(uv,layer),0);
  float4 fade=NebulaAsteroidFade[layer];
  // The optical profile limits the scatter to the rock's distance. Use the
  // integrated ray radiance as the mean scattering colour of that medium.
  float3 haze=medium.rgb*fade.w/max(1-medium.a,0.001);
  float3 fogged=surface*transmittance+haze*(1-transmittance);
  if(fade.y>0) {
   fogged=lerp(fogged,surface,1-smoothstep(fade.x,fade.y,v.eyeDepth));
   float4 veil=NebulaAsteroidVeil[layer];
   if(veil.w>0) {
    float veilWeight=smoothstep(0.65,1.4,v.eyeDepth/veil.w);
    float3 localFog=medium.rgb*fade.w/max(1-medium.a,0.16);
    fogged=lerp(fogged,lerp(veil.rgb,localFog,0.35),veilWeight);
   } else if(fade.z>0) {
    float start=max(1000.0,fade.z*0.37);
    float remaining=1-saturate((v.eyeDepth-start)/max(50.0,fade.z*0.76-start));
    float3 farHaze=medium.rgb*fade.w/max(1-medium.a,0.12);
    fogged=lerp(fogged,farHaze,1-remaining*remaining);
   }
  }
  surface=fogged;
 }
 return LinearToSrgb(max(surface,0));
}
#endif

float4 PSMain(Varying v):SV_Target {
 if(AlphaTest.w)clip(-1);
 float4 uv=ProjectUv(v.uv0,Stages[0].coord.y),t=1;
 if(PlanetMaterial.y!=0)uv.x+=GasLongitude(uv.y);
#if CUBE0
 if(Stages[0].coord.z)t=Image0.Sample(Sampler0,uv.xyz);
#else
 if(Stages[0].coord.z)t=Image0.Sample(Sampler0,uv.xy);
#endif
 const bool linearWorld=Blend.z!=0;
 // The FP16 blend target carries display values so retail blend states can
 // compose clouds, stars and effects without changing their encoded math.
 float4 encodedTexture=t;
 if(linearWorld && (Blend.w&1)!=0)encodedTexture.rgb=LinearToSrgb(t.rgb);
 float4 c=Combine(0,v.color,v.color,encodedTexture,v.specular);
#if LIGHTING && HAS_NORMAL
 float4 material=MaterialSource(Sources.x,MaterialDiffuse,v.sourceDiffuse,v.sourceSpecular);
 material.rgb=SrgbToLinear(material.rgb);
 if(linearWorld && (Blend.w&1)==0)t.rgb=SrgbToLinear(t.rgb);
 float4 base=Combine(0,material,material,t,v.sourceSpecular);
#endif
#if STAGE1
 uv=ProjectUv(v.uv1,Stages[1].coord.y);t=1;
#if CUBE1
 if(Stages[1].coord.z)t=Image1.Sample(Sampler1,uv.xyz);
#else
 if(Stages[1].coord.z)t=Image1.Sample(Sampler1,uv.xy);
#endif
 encodedTexture=t;
 if(linearWorld && (Blend.w&2)!=0)encodedTexture.rgb=LinearToSrgb(t.rgb);
#if LIGHTING && HAS_NORMAL
 float3 legacyBase=c.rgb;
#endif
 c=Combine(1,c,v.color,encodedTexture,v.specular);
#if LIGHTING && HAS_NORMAL
 const bool addAfterLighting=linearWorld && Stages[1].color.x==7; // D3DTOP_ADD
 const float3 emissive=addAfterLighting?SrgbToLinear(c.rgb)-SrgbToLinear(legacyBase):0;
 if(linearWorld && (Blend.w&2)==0)t.rgb=SrgbToLinear(t.rgb);
 if(!addAfterLighting)base=Combine(1,base,material,t,v.sourceSpecular);
#endif
#endif
 if(Options.y!=0)c.rgb=saturate(c.rgb+v.specular.rgb);
#if LIGHTING && HAS_NORMAL
 if(linearWorld) {
  float3 shaded=max(0,ShadeWorld(base.rgb,v,ProjectUv(v.uv0,Stages[0].coord.y).xy));
  // Read the previous frame's smoothly adapted exposure. Convert the
  // filmic result to display space before legacy materials blend over it.
  float exposure=WorldExposure.Load(int3(0,0,0));
  float3 x=shaded*max(exposure,0.85);
  // Preserve low radiance such as ambient fill and compress sunlit highlights.
  // A unit slope at black keeps the texture detail of unlit hull surfaces.
  float3 mapped=x*(1+x/16)/(1+x);
#if STAGE1
  // Preserve the legacy ADD strength in display-linear space after exposure.
  mapped+=emissive;
#endif
  if((Blend.w&256)!=0) {
   // The texture and field tint set the surface's brightness budget. Compress
   // the direct light within it so lit facets keep relief without a bright sheen.
   float3 budget=.0025+6*base.rgb;
   mapped=budget*mapped/(mapped+.55*budget)+1.1*base.rgb;
  }
  if((Blend.w&128)!=0) {
   // Keep the field's authored surface hue. Modern lighting still sets the relief and brightness.
   const float3 luma=float3(0.2126,0.7152,0.0722);
   float3 authored=SrgbToLinear(saturate(c.rgb));
   float authoredLuma=dot(authored,luma);
   if(authoredLuma>1e-5)mapped=authored*(dot(mapped,luma)/authoredLuma);
  }
  c.rgb=LinearToSrgb(mapped);
 }
#endif
#if LIGHTING && HAS_NORMAL
 if(PlanetMaterial.x!=0)c=ShadePlanetAtmosphere(c,v);
#endif
 if(AlphaTest.x) {
  uint f=AlphaTest.y;float a=floor(saturate(c.a)*255+.5),ref=AlphaTest.z;
  bool accepted=f==8||(f==2&&a<ref)||(f==3&&a==ref)||(f==4&&a<=ref)||(f==5&&a>ref)||(f==6&&a!=ref)||(f==7&&a>=ref);
  clip(accepted?1:-1);
 }
#if FOG
 // D3D table fog uses device Z for affine projections, reciprocal RHW otherwise.
 bool affine=Projection[0][3]==0 && Projection[1][3]==0 && Projection[2][3]==0 && Projection[3][3]==1;
 float tableDepth=affine?v.position.z:rcp(v.position.w);
 float fog=Options.w!=0?FogFactor(Options.w,tableDepth):v.fog;
 c.rgb=lerp(FogColor.rgb,c.rgb,saturate(fog));
#endif
#if NEBULA_EFFECTS
 if((Blend.w&512)!=0)c.rgb=FogFadingAsteroid(c.rgb,v);
 else {
  float transmitted=EffectTransmittance(v);
  if(transmitted<1)c.rgb=LinearToSrgb(SrgbToLinear(c.rgb)*transmitted);
 }
#endif
 return linearWorld ? float4(max(c.rgb,0),saturate(c.a)) : saturate(c);
}
