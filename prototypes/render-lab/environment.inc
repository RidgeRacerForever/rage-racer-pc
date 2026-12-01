// Directional environment shared by the sky, the water horizon and rough vehicle reflections.
// The cube is static for one environment palette. Object transforms never invalidate it.
static Texture* environmentCube(Engine& engine,const RenderCamera& cam,unsigned edge) {
    const auto& clouds=labsky::rageLabCloudField;
    auto pixels=std::make_unique<std::vector<uint8_t>>(6*edge*edge*4);
    auto fillFace=[&](unsigned face) {
      for(unsigned y=0;y<edge;++y) for(unsigned x=0;x<edge;++x) {
        float u=2.f*(x+0.5f)/edge-1.f, v=2.f*(y+0.5f)/edge-1.f;
        float3 rays[]={{1,-v,-u},{-1,-v,u},{u,1,v},{u,-1,-v},{u,-v,1},{-u,-v,-1}};
        float3 ray=normalize(rays[face]);
        float h=ray.y;
        float3 horizon=vector(cam.skyHorizonColor),middle=vector(cam.skyColor),top=vector(cam.skyTopColor);
        float3 rgb=mix(horizon,middle,smoothstep(0.f,0.20f,h));
        rgb=mix(rgb,top,smoothstep(0.2f,0.7f,h));
        if(h<0) {
            float3 sea=mix(vector(cam.skyBottomColor),float3{0.025f,0.13f,0.19f},0.48f);
            rgb=mix(sea,horizon,0.65f*std::pow(1+h,5));
        } else {
            unsigned stride=labsky::faceSize/edge;
            auto sample=clouds[(face*labsky::faceSize+y*stride+stride/2)*labsky::faceSize+x*stride+stride/2];
            float3 shadow=mix(middle,horizon,.28f)*.52f+float3{.14f,.16f,.20f};
            float3 lit=mix(horizon,float3{1.f,.98f,.95f},.72f);
            float3 cloud=mix(shadow,lit,smoothstep(.42f,.90f,sample.light/255.f));
            rgb=mix(rgb,cloud,sample.coverage/255.f);
        }
        size_t j=4*((face*edge+y)*edge+x);
        for(int c=0;c<3;++c) (*pixels)[j+c]=uint8_t(std::clamp(rgb[c],0.f,1.f)*255.f+0.5f);
        (*pixels)[j+3]=255;
      }
    };
    if(edge==labsky::faceSize) {
        std::array<std::future<void>,5> workers;
        for(unsigned face=1;face<6;++face) workers[face-1]=std::async(std::launch::async,fillFace,face);
        fillFace(0);
        for(auto& worker:workers) worker.get();
    } else {
        for(unsigned face=0;face<6;++face) fillFace(face);
    }
    auto* cube=Texture::Builder().width(edge).height(edge).levels(0xff).sampler(Texture::Sampler::SAMPLER_CUBEMAP)
        .format(Texture::InternalFormat::SRGB8_A8).usage(Texture::Usage::DEFAULT|Texture::Usage::GEN_MIPMAPPABLE).build(engine);
    auto* data=pixels.release();
    cube->setImage(engine,0,0,0,0,edge,edge,6,Texture::PixelBufferDescriptor(data->data(),data->size(),
        Texture::Format::RGBA,Texture::Type::UBYTE,[](void*,size_t,void* p){delete static_cast<std::vector<uint8_t>*>(p);},data));
    cube->generateMipmaps(engine);
    return cube;
}
