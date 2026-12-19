// Included in the AppSession implementation, after the BETA scene helpers.
#include "CoopMenu.inl"
#include "CoopClub.inl"

struct CouchController {
    double floorHeight{};
    Coop::Player state;
    HandlingShovel shovel;
    VehicleLab::PlanetRoad walk;
    WORD previous{};
    bool connected{},chase{},engine{true};
    Coop::Command Read(const XINPUT_STATE* pad){
        Coop::Command c{};c.engine=engine;
        if(!pad){connected=false;previous=0;c.brake=1.f;c.rear=true;return c;}
        const auto& g=pad->Gamepad;
        const WORD edge=connected?WORD(g.wButtons&~previous):0;
        previous=g.wButtons;connected=true;
        const auto left=Coop::Stick(g.sThumbLX,g.sThumbLY,XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE);
        const auto right=Coop::Stick(g.sThumbRX,g.sThumbRY,XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE);
        c.x=left[0];c.y=left[1];c.lookX=right[0];c.lookY=right[1];
        const auto trigger=[](BYTE x){return std::max(0.f,(float(x)-30.f)/225.f);};
        c.gas=trigger(g.bRightTrigger);c.brake=trigger(g.bLeftTrigger);
        c.rear=(previous&XINPUT_GAMEPAD_B)!=0;
        c.use=(edge&XINPUT_GAMEPAD_A)!=0;
        c.next=(edge&(XINPUT_GAMEPAD_X|XINPUT_GAMEPAD_RIGHT_SHOULDER))!=0;
        c.previous=(edge&XINPUT_GAMEPAD_LEFT_SHOULDER)!=0;
        c.equip=(edge&XINPUT_GAMEPAD_X)!=0;
        c.lift=(edge&XINPUT_GAMEPAD_RIGHT_SHOULDER)!=0;
        c.lamp=c.previous;
        c.reset=(edge&XINPUT_GAMEPAD_BACK)!=0;
        const auto axis=[](WORD buttons,WORD pos,WORD neg){return int(bool(buttons&pos))-int(bool(buttons&neg));};
        c.aimX=float(axis(previous,XINPUT_GAMEPAD_DPAD_RIGHT,XINPUT_GAMEPAD_DPAD_LEFT));
        c.aimY=float(axis(previous,XINPUT_GAMEPAD_DPAD_UP,XINPUT_GAMEPAD_DPAD_DOWN));
        c.shift=axis(edge,XINPUT_GAMEPAD_DPAD_UP,XINPUT_GAMEPAD_DPAD_DOWN);
        if(state.riding&&(edge&XINPUT_GAMEPAD_Y))engine=!engine;
        if(c.reset||(c.use&&!state.riding))engine=true;
        c.engine=engine;
        if(state.riding&&(edge&XINPUT_GAMEPAD_RIGHT_THUMB))chase=!chase;
        return c;
    }
    static WorldPoint Axis(FXMMATRIX m,XMFLOAT3 a){
        const auto d=TransformDirection(a,m);
        return {d.x,d.y,d.z};
    }
    static WorldPoint Eye(const FrameInput& f){
        const auto p=f.head.p;
        return WorldPoint{p.x,p.y,p.z}+f.headResidual;
    }
    static void Place(FrameInput& f,WorldPoint p){
        f.head.p={float(p.x),float(p.y),float(p.z)};
        f.headResidual=p-WorldPoint{f.head.p.x,f.head.p.y,f.head.p.z};
    }
    void Step(unsigned id,BetaVehicleManager& cars,FrameInput& f,const Coop::Command& c,float dt,CoopClub& club){
        auto& s=state;
        const auto seat=cars.LocalSeat(id);
        if(club.seat[id]>=0&&(c.reset||c.use||c.rear||!connected)){
            club.seat[id]=-1;
            if(!c.reset)s.pitch=0;
        }else if(!s.riding&&c.use&&floorHeight>=CoopClub::upper-.01){
            club.Select(id,club.Local(walk.origin));
        }
        if(club.seat[id]>=0){
            const auto p=club.monitors[club.seat[id]];
            Place(f,p+WorldPoint{0,0,.245});
            f.head.q=FromMatrix(XMMatrixRotationY(XM_PI)).q;
            return;
        }
        if(c.reset){floorHeight=0;s.riding=true;s.pitch=s.yaw=0.f;}
        else if(c.use){
            if(s.riding){
                walk.Locate(seat);
                walk.Move(id?1.25:-1.25,0.);
                s.riding=false;s.pitch=.42f;s.yaw=0;
            }else if(floorHeight<.01&&(walk.origin-walk.surface.body.Surface(seat)).Length()<VehicleInteraction::ApproachMeters){
                s.riding=true;s.pitch=s.yaw=0;
            }
        }
        s.yaw=std::remainder(s.yaw+c.lookX*dt*2.65f,XM_2PI);
        s.pitch=std::clamp(s.pitch-c.lookY*dt*1.85f,-1.3f,1.48f);
        cars.TickLocal(id,f,c,s.riding);
        shovel.SelectLocal(!s.riding&&s.tool==Coop::Tool::Shovel);
        if(s.riding){
            f.controlContext=ControlContext::GroundVehicle;
            const auto base=Matrix(f.head);
            const auto look=XMMatrixRotationRollPitchYaw(s.pitch+(chase?.25f:0.f),s.yaw,0)*base;
            f.head.q=FromMatrix(look).q;
            if(chase)Place(f,Eye(f)+Axis(base,{0,1.8f,-4.6f}));
            return;
        }
        if(c.next!=c.previous)s.Cycle(c.next?1:-1);
        shovel.SelectLocal(s.tool==Coop::Tool::Shovel);
        const float sn=std::sin(s.yaw),cs=std::cos(s.yaw);
        const auto last=walk;
        walk.Move((c.x*cs+c.y*sn)*dt*3.6,(c.y*cs-c.x*sn)*dt*3.6);
        auto q=club.Local(walk.origin);
        if(!Playfield::Walk(club.Local(last.origin),q,floorHeight)){
            walk=last;q=club.Local(walk.origin);
        }
        auto& earth=*ActivePlanetSoil;
        auto floor=earth.Floor(walk.origin);
        if(!floor)floor=walk.surface.RadialContact(walk.origin);
        auto ground=floor.value_or(walk.origin);
        const bool room=Playfield::Interior(q);
        const bool pavement=(std::abs(q.x-6.)<=36.&&std::abs(std::abs(q.z-16.)-6.)<=1.5)||
            (std::abs(q.x)<=1.25&&q.z>=5.&&q.z<=8.5);
        if(room||pavement)ground.y=club.slab.y+floorHeight;
        const auto eye=ground+walk.up*1.62;
        const auto look=XMMatrixRotationRollPitchYaw(s.pitch,s.yaw,0)*walk.Basis();
        f.head.q=FromMatrix(look).q;Place(f,eye);
        if(room)return;
        const auto forward=Axis(look,{0,0,1});
        const auto grip=eye-walk.up*.42+Axis(look,{.18f,0,.18f});
        if(shovel.Equipped()){
            if(shovel.Pull(c.gas))shovel.Use(earth,grip,forward);
        }else if(s.tool!=Coop::Tool::Hands&&c.gas>.12f&&f.time>=s.sprayAt){
            Matter::SoilHistory h{};
            switch(s.tool){
                case Coop::Tool::Snow:h.snowFraction=1.;break;
                case Coop::Tool::Mud:h.forgivingMudFraction=1.;break;
                case Coop::Tool::Water:h.waterFraction=1.;break;
                case Coop::Tool::Moss:h.mossFraction=1.;break;
                default:return;
            }
            earth.Project(grip+forward*.38,forward,h);s.sprayAt=f.time+1./24.;
        }
    }
    const wchar_t* Label(unsigned id)const{
        if(!connected)return L"manette ?";
        if(state.riding&&!engine)return L"moteur coupe (Y)";
        if(state.riding)return id?L"Big Red":L"FourTrax";
        constexpr const wchar_t* tools[]={L"mains",L"pelle",L"neige",L"boue",L"eau",L"mousse"};
        return tools[unsigned(state.tool)];
    }
};

LoopResult RunCouch(std::atomic<bool>& stop,std::atomic<bool>& frameSeen,HWND window,InputSystem& input,
                    SceneData& scene,WorldRegistry& world,JobSystem& jobs,RenderContributions contributions,
                    BuildingCampus& campus,TerrBenchFlora& flora,BetaVehicleManager& vehicles,SurfaceSupply& soil,
                    AtmosphereSettings atmosphere,MaterialProfiles& materials,const std::filesystem::path& profileFolder){
    const bool split=couchMenu.split;
    const unsigned count=split?2u:1u;
    CoopClub club(scene,world,campus,profileFolder);
    DiagnosticLine(split?"coop players=2 output=desktop earth=1 vehicles=fourtrax,bigred\r\n":"coop players=1 output=desktop earth=1 vehicles=fourtrax\r\n");
    PostMessageW(window,OutputWindowMessage,1,0);
    DesktopOutput screen;
    Graphics graphics;
    graphics.InitializeDesktop();
    graphics.SetMaterialTuning(materials.Values());
    graphics.SetBuildingRevision(campus.Revision(),campus.Lights());
    const auto spawn=campus.ReceptionSpawn(5.f);
    world.SetViewer(spawn.x,spawn.z);
    if(ReceptionHasPlants())flora.UpdateFreeplay(world,campus,spawn);
    const auto size=[&]{
        RECT r{};if(!GetClientRect(window,&r))Fail("Coop window");
        return std::array<uint32_t,2>{uint32_t(std::max<LONG>(2,r.right)),uint32_t(std::max<LONG>(1,r.bottom))};
    };
    const auto initial=size();
    screen.Create(window,graphics.Device(),graphics.Queue(),initial[0],initial[1],split);
    uint32_t width{},height{};
    auto configure=[&]{
        width=split?(screen.Width()+1)/2:screen.Width();height=screen.Height();
        OutputSurface out{};out.width=width;out.height=height;out.viewCount=count;out.desktop=true;
        out.format=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        for(unsigned i=0;i<DesktopOutput::BufferCount;++i){
            out.colors.push_back(split?screen.Views():screen.Color(i));
            if(split)out.splitBackBuffers.push_back(screen.Color(i));
        }
        out.depths.push_back(screen.Depth());
        graphics.ConfigureOutput(out,scene,jobs,contributions);
        graphics.SetDeveloperMode(false);
        graphics.SetAtmosphere(atmosphere);
        graphics.WaitBootstrapFrame();
    };
    configure();
    MarkDiagnosticStartupProgress();
    const auto projection=[&]{return .5*height/atmosphere.mg2PixelError;};
    soil.Prime(graphics,world,{spawn.x,spawn.y,spawn.z},projection());
    Coop::Seats seats;
    if(!split)seats.port[0]=couchMenu.port;
    std::array<CouchController,2> players{};
    std::array<std::optional<VehicleGrassContact>,2> grass;
    for(unsigned i=0;i<count;++i){
        players[i].walk.surface={campus.Territory().Body(),TerritorialCatalog::Side*.5};
        if(scene.forestPopulation)grass[i].emplace(scene.forestPopulation);
    }
    uint64_t serial=0,submitted=0;
    auto previous=QpcCounter();
    double clock=0.,sampleTime=0.;
    unsigned samples=0;
    std::wstring title;
    while(!stop.load(std::memory_order_relaxed)){
        if(IsIconic(window)){vehicles.UpdateAudio(false);Sleep(20);previous=QpcCounter();continue;}
        const auto dims=size();
        if(dims[0]!=screen.Width()||dims[1]!=screen.Height()){
            graphics.ReleaseOutput();screen.Resize(dims[0],dims[1]);configure();
        }
        const bool focus=GetForegroundWindow()==window;
        if(focus&&(GetAsyncKeyState(VK_ESCAPE)&0x8000))break;
        const auto now=QpcCounter();
        const double elapsed=QpcSeconds(now-previous);
        previous=now;
        const double dt=std::clamp(elapsed,.00001,.05);
        clock+=dt;++serial;
        std::array<XINPUT_STATE,XUSER_MAX_COUNT> pads{};
        unsigned mask=0;
        for(unsigned i=0;i<pads.size();++i)if(XInputGetState(i,&pads[i])==ERROR_SUCCESS)mask|=1u<<i;
        seats.Poll(mask,split&&focus&&(GetAsyncKeyState('F')&0x8000));
        XRFrame frame{};
        frame.begun=frame.render=frame.ready=frame.tracked=frame.headValid=true;
        frame.color=screen.CurrentIndex();frame.viewCount=count;frame.worldEyesValid=true;
        frame.flipSides=seats.flipped;frame.displayPeriod=XrDuration(dt*1.e9);
        const float aspect=float(width)/float(height);
        std::array<Coop::Command,2> commands{};
        for(unsigned i=0;i<count;++i){
            auto& player=players[i];
            const auto port=seats.port[i];
            const auto c=player.Read(focus&&port>=0&&(mask&(1u<<port))?&pads[port]:nullptr);
            FrameInput f{};f.frameId=serial;f.actionCount=input.ActionCount();f.focused=focus;
            f.targetDisplayTime=int64_t(clock*1.e9);f.targetDisplayQpc=now;
            f.time=f.solarTime=f.weatherTime=clock;
            f.insideSphere=0;
            commands[i]=c;player.Step(i,vehicles,f,c,float(dt),club);
            f.farClipMeters=OasisWorldFarMeters;
            frame.eyes[i]=f.head.p;frame.worldEyes[i]=CouchController::Eye(f);
            const auto view=XMMatrixInverse(nullptr,Matrix(f.head));
            const auto vp=view*XMMatrixPerspectiveFovLH(XM_PIDIV2,aspect,f.SceneFarZ(),f.SceneNearZ());
            XMStoreFloat4x4(&frame.vp[i],vp);
            XMStoreFloat4x4(&frame.inverseVP[i],XMMatrixInverse(nullptr,vp));
            frame.fov[i]={-std::atan(aspect),std::atan(aspect),XM_PIDIV4,-XM_PIDIV4};
            if(!i)frame.input=f;
            if(grass[i])grass[i]->Tick(campus.Territory(),vehicles.LocalWheels(i),f.targetDisplayTime,
                [&](uint32_t id,auto contacts){return graphics.CrushContinentalGrass(id,contacts);});
        }
        club.Tick(graphics,frame,commands,dt,clock);
        if(!split)frame.worldEyes[1]=frame.worldEyes[0];
        const auto left=seats.Side(0),right=seats.Side(1);
        auto label=[&](unsigned i){return std::wstring(i?L"J2 ":L"J1 ")+players[i].Label(i);};
        const auto caption=L"OASIS   "+label(left)+(split?L"     |     "+label(right)+L"     [F] inverser":L"");
        if(title!=caption){title=caption;SetWindowTextW(window,title.c_str());}
        vehicles.UpdateAudio(focus);
        frame.stableHead=frame.input.head;
        campus.AtmosphereContext(frame.input,true);
        const auto basis=Matrix(frame.input.head);
        EarthApproach approach{};
        approach.forward=CouchController::Axis(basis,{0,0,1});
        approach.right=CouchController::Axis(basis,{1,0,0});
        approach.up=CouchController::Axis(basis,{0,1,0});
        approach.left=-aspect;approach.rightEdge=aspect;approach.bottom=-1.;approach.top=1.;
        soil.Advance(graphics,world,frame.worldEyes[0],clock,projection(),dt,approach,split?std::optional{frame.worldEyes[1]}:std::nullopt);
        world.SetViewer(frame.input.head.p.x,frame.input.head.p.z);
        if(graphics.Prepare(frame.input))graphics.Render(frame);
        if(submitted>=32)sampleTime+=elapsed;
        if(!frame.submitted){SwitchToThread();continue;}
        if(++submitted<=32)graphics.WaitBootstrapFrame();
        if(submitted==1)couchMenu.phase=0;
        screen.Present();
        frameSeen.store(true,std::memory_order_release);
        if(submitted==32)DiagnosticLine("coop bootstrap=complete\r\n");
        if(submitted>32){
            ++samples;
            if(sampleTime>=5.){
                char msg[192];
                std::snprintf(msg,sizeof(msg),"coop fps=%.2f controllers=%u separation_m=%.2f flip=%u\r\n",
                    samples/sampleTime,mask,(frame.worldEyes[0]-frame.worldEyes[1]).Length(),unsigned(seats.flipped));
                DiagnosticLine(msg);sampleTime=0.;samples=0;
            }
        }
    }
    vehicles.UpdateAudio(false);
    graphics.ReleaseOutput();
    return LoopResult::Exit;
}
