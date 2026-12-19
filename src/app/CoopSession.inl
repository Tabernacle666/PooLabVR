// Included in the AppSession implementation, after the BETA scene helpers.
#include "CoopMenu.inl"
#include "CoopClub.inl"

struct CouchController {
    double floorHeight{};
    Coop::Player state;
    Coop::Blade blade;
    Coop::Swing swing;
    VehicleLab::PlanetRoad walk;
    WORD previous{};
    bool connected{};
    Coop::Command Read(const XINPUT_STATE* pad){
        Coop::Command c{};
        if(!pad){connected=false;previous=0;c.allBrake=true;return c;}
        const auto& g=pad->Gamepad;
        const WORD edge=connected?WORD(g.wButtons&~previous):0;
        previous=g.wButtons;connected=true;
        const auto left=Coop::Stick(g.sThumbLX,g.sThumbLY,XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE);
        const auto right=Coop::Stick(g.sThumbRX,g.sThumbRY,XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE);
        c.x=left[0];c.y=left[1];c.lookX=right[0];c.lookY=right[1];
        const auto trigger=[](BYTE x){return std::max(0.f,(float(x)-30.f)/225.f);};
        c.gas=trigger(g.bRightTrigger);c.brake=trigger(g.bLeftTrigger);
        c.use=(edge&XINPUT_GAMEPAD_B)!=0;
        c.capture=(edge&XINPUT_GAMEPAD_BACK)!=0;
        c.menu=(edge&XINPUT_GAMEPAD_START)!=0;
        c.next=!state.riding&&(edge&XINPUT_GAMEPAD_A)!=0;
        if(state.riding){
            c.allBrake=(g.wButtons&XINPUT_GAMEPAD_A)!=0;
            c.checkGround=(edge&XINPUT_GAMEPAD_A)!=0;
            c.camera=(edge&XINPUT_GAMEPAD_RIGHT_SHOULDER)!=0;
            c.hitch=(edge&XINPUT_GAMEPAD_LEFT_SHOULDER)!=0;
            c.lamp=(edge&XINPUT_GAMEPAD_X)!=0;
            c.lift=(edge&XINPUT_GAMEPAD_Y)!=0;
            c.aimX=float(bool(previous&XINPUT_GAMEPAD_DPAD_RIGHT))-float(bool(previous&XINPUT_GAMEPAD_DPAD_LEFT));
            c.aimY=float(bool(previous&XINPUT_GAMEPAD_DPAD_UP))-float(bool(previous&XINPUT_GAMEPAD_DPAD_DOWN));
        }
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
    void Step(unsigned id,BetaVehicleManager& cars,FrameInput& f,Coop::Command c,float dt,CoopClub& club,Coop::Lens lens){
        auto& s=state;
        const auto seat=cars.LocalSeat(id);
        auto& earth=*ActivePlanetSoil;
        const auto hide=[&]{blade.valid=false;club.HideTool(id);};
        if(club.seat[id]>=0&&(c.use||!connected)){
            club.seat[id]=-1;s.pitch=0;c.use=false;
        }else if(!s.riding&&c.use&&floorHeight>=CoopClub::upper-.01){
            club.Select(id,club.Local(walk.origin));
        }
        if(club.seat[id]>=0){
            hide();
            cars.TickLocal(id,f,c,false);
            Place(f,club.monitors[club.seat[id]]+WorldPoint{0,0,.245});
            f.head.q=FromMatrix(XMMatrixRotationY(XM_PI)).q;
            return;
        }
        if(c.use){
            if(s.riding){
                walk.Locate(seat);
                walk.Move(id?1.25:-1.25,0.);
                s.riding=false;s.pitch=.27f;s.yaw=0;
            }else if(floorHeight<.01&&(walk.origin-walk.surface.body.Surface(seat)).Length()<VehicleInteraction::ApproachMeters){
                s.riding=true;s.pitch=s.yaw=0;
            }
            swing={};
        }
        if(s.riding&&c.camera){
            s.thirdPerson=!s.thirdPerson;
            s.pitch=s.yaw=0;
        }
        if(s.riding&&c.checkGround){
            const auto ground=std::isfinite(seat.Length())?walk.surface.RadialContact(seat):std::nullopt;
            c.reset=!ground||!std::isfinite(seat.Length())||
                EarthGeo::Dot(seat-*ground,walk.surface.body.Up(*ground))<.50;
            if(c.reset)s.pitch=s.yaw=0;
        }
        if(!s.riding&&c.next&&!c.use){s.Cycle(1);swing={};}
        swing.Update(s,c,lens,dt);
        cars.TickLocal(id,f,c,s.riding);
        if(s.riding){
            hide();
            f.controlContext=ControlContext::GroundVehicle;
            const auto body=Matrix(f.head);
            const auto look=XMMatrixRotationRollPitchYaw(s.DrivingPitch(),s.yaw,0)*body;
            if(s.thirdPerson){
                const auto pivot=cars.LocalSeat(id)-Axis(body,{0,1,0})*.43;
                auto eye=pivot-Axis(look,{0,0,1})*4.25;
                const auto up=walk.surface.body.Up(eye);
                auto ground=earth.Floor(eye);
                if(!ground)ground=walk.surface.RadialContact(eye);
                if(ground)eye=eye+up*std::max(0.,.32-EarthGeo::Dot(eye-*ground,up));
                Place(f,eye);
            }
            f.head.q=FromMatrix(look).q;
            return;
        }
        const float sn=std::sin(s.yaw),cs=std::cos(s.yaw);
        const auto last=walk;
        walk.Move((c.x*cs+c.y*sn)*dt*3.6,(c.y*cs-c.x*sn)*dt*3.6);
        auto q=club.Local(walk.origin);
        if(!Playfield::Walk(club.Local(last.origin),q,floorHeight)){
            walk=last;q=club.Local(walk.origin);
        }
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
        if(room||!connected){hide();return;}
        if(s.tool==Coop::Tool::Shovel){
            const auto aim=XMMatrixRotationRollPitchYaw(std::clamp(s.pitch+swing.pitch+.16f,-1.4f,1.55f),
                s.yaw+swing.yaw,0)*walk.Basis();
            const auto forward=Axis(aim,{0,0,1}),right=Axis(aim,{1,0,0});
            const auto edge=eye-walk.up*.34+right*.17+forward*1.43;
            club.ShowBlade(id,edge,aim);
            blade.Sweep(earth,edge,right,forward,walk.up,dt);
        }else if(s.tool==Coop::Tool::MatterGun){
            blade.valid=false;
            const auto muzzle=eye+Axis(look,{.13f,-.14f,.58f});
            club.ShowTool(id,muzzle,look,true);
            if(c.gas>.12f&&f.time>=s.sprayAt){
                earth.Project(muzzle,Axis(look,{0,0,1}),club.matter);
                s.sprayAt=f.time+1./24.;
            }
        }else hide();
    }
    const wchar_t* Label(unsigned id)const{
        if(!connected)return L"manette ?";
        if(state.riding)return id?L"Big Red":L"FourTrax";
        constexpr const wchar_t* tools[]={L"mains",L"pelle",L"MatterGun"};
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
    graphics.SetGpuTimestampTiming(true);
    graphics.EnableSphereBaselineTiming(false);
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
    const auto projection=[&]{
        return .5*height/(Coop::Lens(float(width)/height).y*atmosphere.mg2PixelError);
    };
    soil.Prime(graphics,world,{spawn.x,spawn.y,spawn.z},projection());
    LiveCapture capture(AssetPath(L"input.ini"),L"");
    std::array<ULONGLONG,XUSER_MAX_COUNT> probeAt{};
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
    std::vector<double> frameTimes;
    std::array<SphereGpuTimings,12> gpu{};
    double gpuMs=0;unsigned gpuCount=0;
    double updateMs=0,terrainMs=0,renderMs=0,presentMs=0,pendingMs=0;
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
        const auto ms=GetTickCount64();
        for(unsigned i=0;i<pads.size();++i){
            if(ms<probeAt[i])continue;
            if(XInputGetState(i,&pads[i])==ERROR_SUCCESS)mask|=1u<<i;
            else probeAt[i]=ms+500;
        }
        seats.Poll(mask,split&&focus&&(GetAsyncKeyState('F')&0x8000));
        std::array<Coop::Command,2> commands{};
        bool pause=false,screenshot=false;
        for(unsigned i=0;i<count;++i){
            const auto port=seats.port[i];
            commands[i]=players[i].Read(focus&&port>=0&&(mask&(1u<<port))?&pads[port]:nullptr);
            pause|=commands[i].menu;screenshot|=commands[i].capture;
        }
        if(pause){
            vehicles.UpdateAudio(false);
            couchMenu.restart=PauseCouch(window,stop);
            if(couchMenu.restart)break;
            for(auto& player:players){player.connected=false;player.blade.valid=false;}
            previous=QpcCounter();
            continue;
        }
        if(screenshot)capture.Queue();
        capture.Poll();
        XRFrame frame{};
        frame.begun=frame.render=frame.ready=frame.tracked=frame.headValid=true;
        frame.color=screen.CurrentIndex();frame.viewCount=count;frame.worldEyesValid=true;
        frame.flipSides=seats.flipped;frame.displayPeriod=XrDuration(dt*1.e9);
        const float aspect=float(width)/float(height);
        const Coop::Lens lens(aspect);
        VehicleLab::VehicleSoundField sound;
        sound.count=count;
        for(unsigned i=0;i<count;++i){
            auto& player=players[i];
            FrameInput f{};f.frameId=serial;f.actionCount=input.ActionCount();f.focused=focus;
            f.targetDisplayTime=int64_t(clock*1.e9);f.targetDisplayQpc=now;
            f.time=f.solarTime=f.weatherTime=clock;
            f.insideSphere=0;
            player.Step(i,vehicles,f,commands[i],float(dt),club,lens);
            f.farClipMeters=OasisWorldFarMeters;
            frame.eyes[i]=f.head.p;frame.worldEyes[i]=CouchController::Eye(f);
            sound.listeners[seats.Side(i)]={frame.worldEyes[i],CouchController::Axis(Matrix(f.head),{1,0,0}),
                !player.state.riding&&Playfield::Interior(club.Local(player.walk.origin))};
            const auto view=XMMatrixInverse(nullptr,Matrix(f.head));
            const auto vp=view*XMMatrixPerspectiveFovLH(2.f*std::atan(lens.y),aspect,f.SceneFarZ(),f.SceneNearZ());
            XMStoreFloat4x4(&frame.vp[i],vp);
            XMStoreFloat4x4(&frame.inverseVP[i],XMMatrixInverse(nullptr,vp));
            frame.fov[i]={-std::atan(lens.x),std::atan(lens.x),std::atan(lens.y),-std::atan(lens.y)};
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
        vehicles.UpdateAudio(focus,sound);
        frame.stableHead=frame.input.head;
        campus.AtmosphereContext(frame.input,true);
        const auto basis=Matrix(frame.input.head);
        EarthApproach approach{};
        approach.forward=CouchController::Axis(basis,{0,0,1});
        approach.right=CouchController::Axis(basis,{1,0,0});
        approach.up=CouchController::Axis(basis,{0,1,0});
        approach.left=-lens.x;approach.rightEdge=lens.x;approach.bottom=-lens.y;approach.top=lens.y;
        const auto terrainStart=QpcCounter();
        soil.Advance(graphics,world,frame.worldEyes[0],clock,projection(),dt,approach,split?std::optional{frame.worldEyes[1]}:std::nullopt);
        world.SetViewer(frame.input.head.p.x,frame.input.head.p.z);
        const auto renderStart=QpcCounter();
        if(graphics.Prepare(frame.input)){
            capture.Prepare(graphics);
            graphics.Render(frame);
            capture.Submitted(graphics);
        }
        const auto received=graphics.ReadSphereGpuTimings(gpu);
        for(size_t i=0;i<received;++i)if(gpu[i].frame>32&&gpu[i].gpuFrameSpanMs>=0){
            gpuMs+=gpu[i].gpuFrameSpanMs;++gpuCount;
        }
        const auto beforePresent=QpcCounter();
        if(submitted>=32){
            sampleTime+=elapsed;pendingMs+=1000.*elapsed;
            updateMs+=1000.*QpcSeconds(terrainStart-now);
            terrainMs+=1000.*QpcSeconds(renderStart-terrainStart);
            renderMs+=1000.*QpcSeconds(beforePresent-renderStart);
        }
        if(!frame.submitted){SwitchToThread();continue;}
        if(++submitted<=32)graphics.WaitBootstrapFrame();
        if(submitted==1)couchMenu.phase=0;
        screen.Present();
        frameSeen.store(true,std::memory_order_release);
        if(submitted==32)DiagnosticLine("coop bootstrap=complete\r\n");
        if(submitted>32){
            ++samples;
            presentMs+=1000.*QpcSeconds(QpcCounter()-beforePresent);
            frameTimes.push_back(pendingMs);pendingMs=0.;
            if(sampleTime>=5.){
                const auto index=(frameTimes.size()*95+99)/100-1;
                std::nth_element(frameTimes.begin(),frameTimes.begin()+index,frameTimes.end());
                char msg[384];
                std::snprintf(msg,sizeof(msg),"coop fps=%.2f p95_ms=%.2f cpu_update_ms=%.2f terrain_ms=%.2f "
                    "render_submit_ms=%.2f present_ms=%.2f gpu_span_ms=%.2f profile=%d players=%u controllers=%u separation_m=%.2f flip=%u\r\n",
                    samples/sampleTime,frameTimes[index],updateMs/samples,terrainMs/samples,renderMs/samples,presentMs/samples,
                    gpuCount?gpuMs/gpuCount:-1.,couchMenu.profile,count,mask,(frame.worldEyes[0]-frame.worldEyes[1]).Length(),unsigned(seats.flipped));
                DiagnosticLine(msg);sampleTime=0.;samples=0;
                gpuCount=0;gpuMs=0.;frameTimes.clear();updateMs=terrainMs=renderMs=presentMs=0.;
            }
        }
    }
    vehicles.UpdateAudio(false);
    graphics.WaitIdle();capture.Finish(graphics);
    graphics.ReleaseOutput();
    return LoopResult::Exit;
}
