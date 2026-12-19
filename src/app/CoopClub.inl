// Included by CoopSession.inl. One shared building and one shared world.
// Stock meshes keep their metre scale, authored materials and local transforms.
struct CoopClub {
    Matter::SoilHistory matter{};
    bool building{true};
    SceneData& scene;
    WorldRegistry& world;
    BuildingCampus& campus;
    PlanetSurface surface;
    std::filesystem::path storage;
    WorldPoint slab;
    uint32_t cube{};
    std::vector<WorldObject> objects,inside;
    std::vector<uint64_t> resident;
    GhostAssets ghosts;
    GhostWorkers workers;
    std::array<std::unique_ptr<OfficePcRuntime>,4> machines;
    std::array<int,2> seat{-1,-1};
    std::array<WorldPoint,4> monitors{};
    std::vector<std::byte> raster;
    static constexpr float upper=float(Playfield::storey);
    static constexpr float Desk(unsigned i){return -4.4f+2.33f*float(i);}
    WorldPoint Ground(double x,double z)const{
        const auto p=surface.body.center+Playfield::Point(x,z);
        return surface.RadialContact(p).value();
    }
    static XMFLOAT3 Position(WorldPoint p){return {float(p.x),float(p.y),float(p.z)};}
    Playfield::XY Local(WorldPoint p)const{
        if(!building)return {1000,1000};
        const auto q=Playfield::Local(p-surface.body.center);
        return {q.x-Playfield::houseX,q.z-Playfield::houseZ};
    }
    uint32_t Paint(const char* name,float r,float g,float b,float light=0.f){
        AssetMaterial m{};m.colorRoughness={r,g,b,.82f};
        m.emissionMetallic={r*light,g*light,b*light,0};
        const auto i=uint32_t(scene.materials.size());
        scene.materialNames.resize(i);scene.materialNames.emplace_back(name);
        scene.materials.push_back(m);return i;
    }
    void Box(uint32_t mat,float x,float y,float z,float w,float h,float d,float roll=0.f){
        WorldObject o{};o.origin=slab;o.mesh=cube;o.material=mat;o.boundRadius=.867f;
        o.current=FromMatrix(XMMatrixRotationZ(roll)*XMMatrixTranslation(x,y,z));o.previous=o.current;
        o.scale={w,h,d};objects.push_back(o);
    }
    static std::wstring Staged(const wchar_t* key){
        const auto n=GetEnvironmentVariableW(key,nullptr,0);
        std::wstring path(n,L'\0');
        const auto length=n?GetEnvironmentVariableW(key,path.data(),n):0;
        if(!length||length>=n){
            char message[192];
            std::snprintf(message,sizeof(message),"Coop: missing %ls. Run pull_compile_run.bat from team/multiplayer.",key);
            Fail(message);
        }
        path.resize(length);
        return path;
    }
    struct Model {
        std::vector<WorldObject> parts;
        XMFLOAT3 lo{1.e8f,1.e8f,1.e8f},hi{-1.e8f,-1.e8f,-1.e8f};
        uint32_t screen=Invalid;
        float runnerY=1.e8f;
        XMFLOAT3 mid{};
        Model(SceneData& scene,const std::wstring& path){
            auto src=LoadSceneGLTF(path,true,false);
            if(src.objects.empty())Fail("Empty coop model");
            const auto count=scene.mg2ForestParts.size();
            const auto offset=AppendRigidAsset(scene,static_cast<const SceneData&>(src));
            scene.mg2ForestParts.resize(count);
            XMFLOAT3 a=lo,b=hi;
            for(const auto& part:src.objects){
                const auto& range=src.meshes.ranges.at(part.mesh);
                WorldObject o{};o.mesh=offset.firstMesh+part.mesh;o.material=offset.firstMaterial+part.material;
                o.current=part.current;o.scale=part.scale;o.flags=part.flags;
                if(scene.materials.at(o.material).alphaMode==2u)o.flags|=AlphaBlendObject;
                if(part.material<src.materialNames.size()&&src.materialNames[part.material]=="CRT_SCREEN")screen=o.material;
                const bool runner=part.mesh<src.meshNodeNames.size()&&
                    src.meshNodeNames[part.mesh].starts_with("Longrine");
                const auto bounds=range.bounds;
                o.boundRadius=std::max(.001f,bounds.w+Length({bounds.x,bounds.y,bounds.z}));
                parts.push_back(o);
                for(uint32_t j=range.firstVertex;j<range.firstVertex+range.vertexCount;++j){
                    const auto v=src.meshes.vertices.at(j).position;
                    const auto p=TransformPoint({v.x*o.scale.x,v.y*o.scale.y,v.z*o.scale.z},Matrix(o.current));
                    auto grow=[&](XMFLOAT3& l,XMFLOAT3& h){
                        l={std::min(l.x,p.x),std::min(l.y,p.y),std::min(l.z,p.z)};
                        h={std::max(h.x,p.x),std::max(h.y,p.y),std::max(h.z,p.z)};
                    };
                    if(runner)runnerY=std::min(runnerY,p.y);
                    grow(lo,hi);if(o.material==screen)grow(a,b);
                }
            }
            if(screen!=Invalid)mid={(a.x+b.x-lo.x-hi.x)*.5f,(a.y+b.y)*.5f-lo.y,(a.z+b.z-lo.z-hi.z)*.5f};
        }
        void Place(std::vector<WorldObject>& out,WorldPoint foot,float yaw=0,uint32_t display=Invalid)const{
            const auto root=XMMatrixTranslation(-(lo.x+hi.x)*.5f,-lo.y,-(lo.z+hi.z)*.5f)*XMMatrixRotationY(yaw);
            for(auto o:parts){
                o.origin=foot;o.previous=o.current=FromMatrix(Matrix(o.current)*root);
                if(display!=Invalid&&o.material==screen)o.material=display;
                out.push_back(o);
            }
        }
    };
    std::optional<Model> blade;
    std::array<std::vector<uint64_t>,2> toolIds;
    std::array<bool,2> showingGun{};
    std::vector<WorldObject> gun;
    void HideTool(unsigned id){
        auto& ids=toolIds[id];
        if(!ids.empty()){world.ApplyBatch({},ids,{}, {},{},true);ids.clear();}
    }
    void ShowBlade(unsigned id,WorldPoint edge,FXMMATRIX aim){
        // Static GLB import reflects Z. Align the centre marker of the
        // actual cutting edge to the physical sweep, handle toward the player.
        const auto root=XMMatrixTranslation(0,-.012f,.048f)*XMMatrixRotationY(XM_PI)*
                        XMMatrixRotationX(-XM_PIDIV2)*aim;
        ShowTool(id,edge,root,false);
    }
    void ShowTool(unsigned id,WorldPoint edge,FXMMATRIX root,bool projector){
        if(showingGun[id]!=projector)HideTool(id);
        showingGun[id]=projector;
        auto& ids=toolIds[id];
        std::vector<WorldRegistry::Change> changes;
        objects.clear();
        for(auto o:(projector?gun:blade->parts)){
            o.origin=edge;o.previous=o.current=FromMatrix(Matrix(o.current)*root);
            o.flags|=NoCollision;
            if(ids.empty())objects.push_back(o);
            else changes.push_back({ids.at(changes.size()),o});
        }
        if(ids.empty())ids=world.CreateBatch(objects);
        else world.ApplyBatch(changes,{},{});
        objects.clear();
    }
    void Street(uint32_t concrete,uint32_t lamp){
        for(float side:{-1.f,1.f})Box(concrete,6,-.09f,16+side*6,72,.18f,3);
        Box(concrete,0,-.09f,6.75f,2.5f,.18f,3.5f);
        const auto prop=[&](const wchar_t* key,double x,double z,float yaw=0.f){
            Model m(scene,Staged(key));
            m.Place(objects,slab+WorldPoint{x,0,z},yaw);
            return m.hi.y-m.lo.y;
        };
        prop(L"OASIS_COOP_SHELTER",-6,10,XM_PI);
        prop(L"OASIS_COOP_HYDRANT",4,10.8);
        const float pole=prop(L"OASIS_COOP_LAMP",8,10.5);
        Box(lamp,8,pole-.14f,10.5f,.21f,.21f,.21f);
        prop(L"OASIS_COOP_BENCH",22,22,XM_PI);
        prop(L"OASIS_COOP_BIN",24.5,22);
        Model shed(scene,Staged(L"OASIS_COOP_SHED"));
        // Use both ends of the two structural runners. The open door
        // and front step extend outside the footprint and are not anchors.
        auto foot=Ground(Playfield::shedX,Playfield::shedZ);
        double low=1.e8,high=-1.e8;
        for(double x:{-.94,.94})for(double z:{-1.46,1.46}){
            const auto h=Ground(Playfield::shedX+x,Playfield::shedZ+z).y;
            low=std::min(low,h);high=std::max(high,h);
        }
        const double runner=shed.runnerY<1.e7f?shed.runnerY:.010;
        foot.y=low-runner;
        for(auto o:shed.parts){
            o.origin=foot;o.previous=o.current;objects.push_back(o);
        }
        char line[160];std::snprintf(line,sizeof(line),
            "coop shed_runner_gap_mm=%.3f max_embed_mm=%.3f mesh_low=%.4f\r\n",
            1000.*(foot.y+runner-low),1000.*(high-low),shed.lo.y);DiagnosticLine(line);
    }
    void Shell(uint32_t stone,uint32_t timber,uint32_t light){
        const auto brick=Paint("Brique Montreal",.38f,.105f,.064f);
        const auto trim=Paint("Acier peint",.035f,.09f,.092f);
        Box(stone,0,-.15f,0,12.3f,.30f,10.3f);
        Box(timber,-1,upper-.1f,0,10,.2f,10);
        for(float sign:{-1.f,1.f})Box(timber,5,upper-.1f,4*sign,2,.2f,2);
        Box(trim,0,upper*2+.1f,0,12.55f,.30f,10.55f);
        Box(brick,0,upper,-5,12,upper*2,.2f);
        for(float sign:{-1.f,1.f})Box(brick,sign*6,upper,0,.2f,upper*2,10.2f);
        for(float y:{0.f,upper}){
            Box(brick,0,y+2.87f,5,12,.74f,.2f);
            for(float sign:{-1.f,1.f}){
                Box(brick,sign*3.6f,y+.46f,5,4.8f,.92f,.2f);
                for(float x:{1.36f,5.84f})Box(brick,sign*x,y+1.71f,5,.32f,1.58f,.2f);
                Box(trim,sign*3.6f,y+1.71f,5,.08f,1.58f,.14f);
                Box(stone,sign*3.6f,y+.93f,5,4.25f,.09f,.36f);
                Box(light,sign*2.4f,y+2.99f,0,1.8f,.05f,.4f);
            }
        }
        Box(brick,0,upper+1.25f,5,2.4f,2.5f,.2f);
        Box(trim,0,2.53f,5.47f,2.95f,.14f,1.28f);
        for(int i=0;i<18;++i){
            const float h=(i+1)*upper/18;
            Box(timber,5,h*.5f,3-(i+.5f)/3,2,h,1.f/3.f);
            Box(trim,4.04f,h+.45f,3-(i+.5f)/3,.07f,.90f,.07f);
        }
    }
    void Lounge(uint32_t wood){
        Model(scene,Staged(L"OASIS_COOP_ROCKSTAR")).Place(objects,slab+WorldPoint{-3.45,0,-2.68},XM_PI);
        Model(scene,Staged(L"OASIS_COOP_GUITAR")).Place(objects,slab+WorldPoint{-.75,0,-3.45},XM_PI);
        Model(scene,Staged(L"OASIS_COOP_LIBRARY")).Place(objects,slab+WorldPoint{1.8,0,-4.4},XM_PI);
        const auto sofa=Paint("Causeuse velours",.05f,.19f,.185f);
        const auto clay=Paint("Terre cuite",.51f,.15f,.07f),leaf=Paint("Pothos",.09f,.32f,.052f);
        Box(sofa,2,.48f,2.85f,2.26f,.94f,.23f);
        for(float sign:{-1.f,1.f}){
            Box(sofa,2+.5f*sign,.24f,2.35f,.98f,.46f,.84f);
            Box(sofa,2+1.07f*sign,.33f,2.35f,.18f,.66f,.92f);
            for(float side:{-1.f,1.f})Box(wood,2+sign*.65f,.21f,.9f+side*.28f,.08f,.42f,.08f);
        }
        Box(wood,2,.46f,.9f,1.5f,.08f,.74f);
        Box(clay,2.42f,.614f,.9f,.22f,.228f,.22f);
        for(int i=-2;i<=2;++i)Box(leaf,2.42f+i*.068f,.82f,.9f+.05f*(i%2),.077f,.34f,.06f,-i*.52f);
        Box(clay,1.68f,.526f,.9f,.34f,.052f,.25f);
        Box(Paint("Pages",.84f,.76f,.61f),1.68f,.554f,.9f,.32f,.009f,.24f);
    }
    void Office(uint32_t wood,uint32_t steel){
        TextureData vga{};vga.width=1440;vga.height=1080;vga.mips=1;
        vga.format=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;vga.offsets={0};
        raster.resize(1440*1080*4);
        for(unsigned i=0;i<1440*1080;++i){
            raster[i*4+1]=std::byte(i%180<2||i/1440%135<2?77:18);
            raster[i*4+2]=std::byte{31};raster[i*4+3]=std::byte{255};
        }
        vga.bytes=raster;scene.officePcTexture=uint32_t(scene.textures.size());
        scene.textures.push_back(std::move(vga));
        Model crt(scene,AssetPath(L"office1994/CRT14_Vista_Ivoire.glb"));
        Model mouse(scene,AssetPath(L"office1994/Souris_Angulaire_2B_Serie.glb"));
        if(crt.screen==Invalid)Fail("Coop missing CRT_SCREEN");
        std::vector<GhostDesk> desks;
        std::vector<XMFLOAT3> homes;
        ghosts.Install(scene);
        for(unsigned i=0;i<4;++i){
            const float x=Desk(i);
            Box(wood,x,upper+.735f,-3.6f,1.86f,.07f,1.f);
            for(float dx:{-.79f,.79f})Box(steel,x+dx,upper+.35f,-3.6f,.1f,.7f,.86f);
            Box(steel,x,upper+.45f,-2.61f,.5f,.1f,.5f);
            Box(steel,x,upper+.22f,-2.61f,.13f,.44f,.13f);
            Box(steel,x,upper+.7f,-2.38f,.5f,.55f,.09f);
            auto m=scene.materials.at(crt.screen);
            m.unlit=1u;m.alphaMode=0;m.alpha=1;m.doubleSided=1u;m.colorRoughness={1,1,1,1};
            m.albedo=scene.officePcTexture;m.normal=m.metalRough=m.emissive=Invalid;
            m.emissionMetallic={};m.mapping[0]={};
            m.mapping[0].offsetScale={float(i%2)*.5f,float(i/2)*.5f,.5f,.5f};
            const auto mat=uint32_t(scene.materials.size());
            scene.materialNames.resize(mat);scene.materialNames.emplace_back("Coop VGA");scene.materials.push_back(m);
            const auto foot=slab+WorldPoint{x,upper+.77,-3.75};
            crt.Place(objects,foot,crt.mid.z<0?XM_PI:0.f,mat);
            monitors[i]=foot+WorldPoint{crt.mid.z<0?-crt.mid.x:crt.mid.x,crt.mid.y,std::abs(crt.mid.z)};
            mouse.Place(objects,slab+WorldPoint{x-.51,upper+.77,-3.32});
            homes.push_back(Position(slab+WorldPoint{x,upper,-2.61}));
            desks.push_back({i+1,1,homes.back(),Position(slab+WorldPoint{x,upper,4.12}),XM_PI,0.f});
        }
        workers.SetAnchors(world,1994,desks,{}, {},homes);
    }
    CoopClub(SceneData& s,WorldRegistry& w,BuildingCampus& c,const std::filesystem::path& path)
        :scene(s),world(w),campus(c),surface{c.Territory().Body(),TerritorialCatalog::Side*.5},storage(path/"coop-pc"){
        slab=Ground(Playfield::houseX,Playfield::houseZ)+WorldPoint{0,.14,0};
        blade.emplace(scene,Staged(L"OASIS_COOP_SHOVEL"));
        switch(couchMenu.material){
            case 1:matter.snowFraction=1.;break;
            case 2:matter.waterFraction=1.;break;
            case 3:matter.mossFraction=1.;break;
            default:matter.forgivingMudFraction=1.;break;
        }
        building=couchMenu.profile!=1&&couchMenu.profile!=4;
        cube=AppendBuildingBox(scene);
        // Small right-hand projector, local +Z ends at the nozzle.
        const auto grip=Paint("Poignee",.04f,.05f,.065f);
        const auto alloy=Paint("Canon",.21f,.23f,.26f);
        const XMFLOAT3 color[]={{.56f,.21f,.07f},{.81f,.9f,1.f},{.02f,.38f,.92f},{.09f,.6f,.17f}};
        const auto tint=color[couchMenu.material];
        const auto tank=Paint("Cartouche",tint.x,tint.y,tint.z,.3f);
        Box(grip,0,-.058f,-.22f,.052f,.134f,.065f);
        Box(alloy,0,0,-.156f,.084f,.078f,.256f);
        Box(grip,0,0,-.022f,.066f,.062f,.044f);
        Box(tank,0,.048f,-.17f,.074f,.05f,.126f);
        Box(tank,0,0,-.056f,.087f,.08f,.024f);
        gun.swap(objects);
        const auto stone=Paint("Beton",.42f,.397f,.35f),wood=Paint("Noyer",.32f,.154f,.06f);
        if(couchMenu.profile!=4)Street(stone,Paint("Ambre",1,.56f,.15f,5));
        if(building)Shell(stone,wood,Paint("Plafonnier",1,.87f,.62f,3));
        world.CreateBatch(objects);objects.clear();
        if(building){Lounge(wood);Office(wood,Paint("Metal",.071f,.09f,.103f));}
        inside.swap(objects);
        if(!scene.triangleSolids.empty())scene.triangleSolids.resize(scene.meshes.indices.size()/3,Invalid);
    }
    bool Select(unsigned player,Playfield::XY p){
        for(unsigned i=0;i<4;++i)if(std::abs(p.x-Desk(i))<1.12&&std::abs(p.z+2.61)<1.65&&seat[1-player]!=int(i)){
            seat[player]=int(i);return true;
        }
        return false;
    }
    void Tick(Graphics& graphics,XRFrame& frame,const std::array<Coop::Command,2>& commands,double dt,double time){
        if(!building)return;
        // Only the north facade has apertures. Either camera can keep the
        // contents resident, including a player looking in from the street.
        bool visible=false,dirty=false;
        double closest=1.e30;
        XMFLOAT3 head{};
        for(unsigned i=0;i<frame.viewCount;++i){
            const auto q=Local(frame.worldEyes[i]);
            const double dist=(frame.worldEyes[i]-slab).Length();
            if(dist<closest){closest=dist;head=frame.eyes[i];}
            visible|=Playfield::Interior(q)||(q.z>=4.65&&dist<=(resident.empty()?180.:200.));
        }
        if(visible){
            if(resident.empty())resident=world.CreateBatch(inside);
            workers.Tick(world,ghosts,head,true,time,time,false);
        }else if(!resident.empty()){
            workers.Disable(world);world.ApplyBatch({},resident,{}, {},{},true);resident.clear();
        }
        for(int i=0;i<4;++i){
            FrameInput f{};
            const int driver=seat[0]==i?0:seat[1]==i?1:-1;
            if(driver>=0){
                if(!machines[i])machines[i]=std::make_unique<OfficePcRuntime>(
                    std::filesystem::path(AssetPath(L"office1994/runtime")),storage/std::to_string(i+1));
                const auto& cmd=commands[driver];
                f.focused=frame.input.focused;f.controlContext=ControlContext::OfficePc;
                auto& pc=f.officePc;pc.host=i+1;pc.building=1994;pc.awake=true;
                pc.dx=cmd.lookX*float(630.*dt);pc.dy=-cmd.lookY*float(630.*dt);
                pc.leftButton=cmd.gas>.35f;pc.rightButton=cmd.brake>.35f;
                frame.input.controlContext=ControlContext::OfficePc;
            }
            if(!machines[i])continue;
            std::vector<std::byte> pixels;
            machines[i]->Tick(f,graphics,campus,&pixels);
            if(pixels.size()!=raster.size())continue;
            for(unsigned y=0;y<540;++y){
                auto* row=raster.data()+4*((y+540*(i/2))*1440+720*(i%2));
                const auto* src=pixels.data()+8*1440*y;
                for(unsigned x=0;x<720;++x)std::memcpy(row+4*x,src+8*x,4);
            }
            dirty=true;
        }
        if(dirty)graphics.QueueOfficePcFrame(std::vector<std::byte>(raster));
    }
};
