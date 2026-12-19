// Included in the AppSession implementation, after the BETA scene helpers.
#include "CoopMenu.inl"
#include "CoopClub.inl"

struct CouchController {
    double floorHeight{};
    Coop::Player state;
    Coop::Blade blade;
    Coop::Swing swing;
    TreeClimbing tree;
    double eyeHeight=1.62,stride{};
    bool leftFoot{};
    bool UsingHands()const{return tree.Active()||tree.Previewing();}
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
        c.next=!state.vehicle&&(edge&XINPUT_GAMEPAD_A)!=0;
        c.aimX=float(bool(previous&XINPUT_GAMEPAD_DPAD_RIGHT))-float(bool(previous&XINPUT_GAMEPAD_DPAD_LEFT));
        c.aimY=float(bool(previous&XINPUT_GAMEPAD_DPAD_UP))-float(bool(previous&XINPUT_GAMEPAD_DPAD_DOWN));
        if(state.vehicle){
            c.allBrake=(g.wButtons&XINPUT_GAMEPAD_A)!=0;
            c.checkGround=(edge&XINPUT_GAMEPAD_A)!=0;
            c.camera=(edge&XINPUT_GAMEPAD_RIGHT_SHOULDER)!=0;
            c.hitch=(edge&XINPUT_GAMEPAD_LEFT_SHOULDER)!=0;
            c.lamp=(edge&XINPUT_GAMEPAD_X)!=0;
            c.lift=(edge&XINPUT_GAMEPAD_Y)!=0;
            if(state.vehicle==Coop::MunicipalSlot){
                c.toggleLook=(edge&XINPUT_GAMEPAD_RIGHT_THUMB)!=0;
                c.differential=(edge&XINPUT_GAMEPAD_DPAD_LEFT)?1u:(edge&XINPUT_GAMEPAD_DPAD_UP)?2u:
                    (edge&XINPUT_GAMEPAD_DPAD_RIGHT)?3u:0u;
            }
        }else if(!UsingHands()&&state.tool==Coop::Tool::MatterGun){
            c.rateStep=int(bool(edge&XINPUT_GAMEPAD_DPAD_UP))-int(bool(edge&XINPUT_GAMEPAD_DPAD_DOWN));
            c.materialStep=int(bool(edge&XINPUT_GAMEPAD_DPAD_RIGHT))-int(bool(edge&XINPUT_GAMEPAD_DPAD_LEFT));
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
    void Guard(FrameInput& f,BuildingCampus& campus){
        const auto safe=tree.DesktopCamera(campus,f.head.p,f.time);
        if(Length(Sub(safe,f.head.p))>0.f){f.head.p=safe;f.headResidual={};}
    }
    bool Climb(FrameInput& f,const Coop::Command& c,float dt,CoopClub& club,
               CouchHands& models,float ground){
        if(!club.scene.forestPopulation)return false;
        const bool busy=UsingHands();
        if(!busy&&((c.brake<=.05f&&c.gas<=.05f)||
            (state.tool!=Coop::Tool::Hands&&(c.brake<=.05f||c.gas<=.05f))))return false;
        const auto& actions=StandardVrActions();
        auto& trigger=f.State(actions.grab);
        auto& hand=f.State(actions.handPose);
        trigger.active=hand.active={true,true};
        trigger.scalar={c.brake,c.gas};
        for(unsigned h=0;h<2;++h){
            const auto p=Coop::Reach::Palm(h,c);
            hand.pose[h].tracked=connected;
            hand.pose[h].pose.p={p.x,p.y,p.z};
        }
        if(busy)state.pitch=std::clamp(state.pitch-c.aimY*dt*1.6f,-1.35f,1.35f);
        const auto raw=FromMatrix(XMMatrixRotationX(state.pitch));
        const auto p=f.head.p;
        const auto walking=XMMatrixRotationY(state.yaw)*walk.Basis()*XMMatrixTranslation(p.x,p.y,p.z);
        XMFLOAT4X4 rig{};
        const Coop::ClimbPad::Sticks sticks{{{c.x,c.y},{c.lookX,c.lookY}}};
        const auto result=tree.Step(f,raw,actions.grab,actions.handPose,club.campus,walking,true,
                                    {c.aimX,0.f},1.85f,rig,ground,sticks);
        if(result==TreeClimbing::Result::None&&!tree.Previewing())return false;
        auto transform=walking;
        if(result==TreeClimbing::Result::None){
            if(c.brake>.05f&&c.gas>.05f){
                f.head.p=tree.ApproachTrunk(p,dt);
                Guard(f,club.campus);
                walk.Locate(walk.surface.body.Surface(Eye(f)));
                const auto delta=Sub(f.head.p,p);
                transform=walking*XMMatrixTranslation(delta.x,delta.y,delta.z);
            }
        }else{
            transform=XMLoadFloat4x4(&rig);
            f.head=FromMatrix(Matrix(raw)*transform);f.headResidual={};
            Guard(f,club.campus);
            walk.Locate(walk.surface.body.Surface(Eye(f)));
            if(result==TreeClimbing::Result::Landed){
                const auto forward=Axis(transform,{0,0,1});
                state.yaw=float(std::atan2(EarthGeo::Dot(forward,walk.right),EarthGeo::Dot(forward,walk.forward)));
                if(ActivePlanetSoil)ActivePlanetSoil->Footstep(Eye(f),{},4.);
                eyeHeight=.45;
                return true;
            }
        }
        for(unsigned h=0;h<2;++h){
            auto palm=hand.pose[h].pose;
            if(!tree.Active())palm.p.z=.16f;
            models.hands[h]=FromMatrix(XMMatrixRotationX(-XM_PIDIV2)*Matrix(palm)*transform);
        }
        tree.ApplyGloves(models.hands);
        state.tool=Coop::Tool::Hands;
        swing={};
        return true;
    }
    void Step(unsigned id,BetaVehicleManager& cars,FrameInput& f,Coop::Command c,float dt,CoopClub& club,Coop::Lens lens,CouchHands& models,
              std::optional<unsigned> occupied){
        auto& s=state;
        const bool climbing=UsingHands();
        if(climbing){c.use=false;c.next=false;c.materialStep=0;}
        auto& earth=*ActivePlanetSoil;
        const auto hide=[&]{blade.valid=false;club.HideTool(id);};
        if(club.seat[id]>=0&&(c.use||!connected)){
            club.seat[id]=-1;s.pitch=0;c.use=false;
        }else if(!s.vehicle&&c.use&&floorHeight>=CoopClub::upper-.01){
            club.Select(id,club.Local(walk.origin));
        }
        if(club.seat[id]>=0){
            hide();
            Place(f,club.monitors[club.seat[id]]+WorldPoint{0,0,.245});
            f.head.q=FromMatrix(XMMatrixRotationY(XM_PI)).q;
            return;
        }
        if(c.use){
            tree.ResetDesktopCamera();
            if(s.vehicle){
                eyeHeight=1.62;
                if(const auto door=cars.LocalExit(*s.vehicle))walk.Locate(walk.surface.body.Surface(*door));
                else {
                    walk.Locate(cars.LocalSeat(*s.vehicle));
                    walk.Move(*s.vehicle?1.25:-1.25,0.);
                }
                s.vehicle.reset();s.pitch=.27f;s.yaw=0;
            }else if(floorHeight<.01){
                const auto distance=[&](unsigned slot){
                    return (walk.origin-walk.surface.body.Surface(cars.LocalSeat(slot))).Length();
                };
                s.Board({distance(0),distance(1),distance(Coop::SpxSlot),distance(Coop::MunicipalSlot)},VehicleInteraction::ApproachMeters,occupied);
            }
            swing={};
        }
        if(s.vehicle&&c.camera){
            tree.ResetDesktopCamera();
            s.thirdPerson=!s.thirdPerson;
            s.pitch=s.yaw=0;
        }
        if(s.vehicle&&*s.vehicle!=Coop::SpxSlot&&c.checkGround){
            const auto seat=cars.LocalSeat(*s.vehicle);
            const auto ground=std::isfinite(seat.Length())?walk.surface.RadialContact(seat):std::nullopt;
            c.reset=!ground||!std::isfinite(seat.Length())||
                EarthGeo::Dot(seat-*ground,walk.surface.body.Up(*ground))<.50;
            if(c.reset){s.pitch=s.yaw=0;tree.ResetDesktopCamera();}
        }
        if(!s.vehicle&&c.next&&!c.use){s.Cycle(1);swing={};}
        if(!climbing)swing.Update(s,s.ViewCommand(c),lens,dt);
        if(!climbing)s.AdjustGun(c);
        if(s.vehicle){
            cars.TickLocal(*s.vehicle,f,c,true);
            hide();
            f.controlContext=ControlContext::GroundVehicle;
            const auto body=Matrix(f.head);
            const auto look=XMMatrixRotationRollPitchYaw(s.DrivingPitch(),s.yaw,0)*body;
            if(s.thirdPerson){
                const auto pivot=cars.LocalSeat(*s.vehicle)-Axis(body,{0,1,0})*.43;
                const bool machine=s.vehicle==Coop::MunicipalSlot;
                auto eye=pivot-Axis(look,{0,0,1})*(machine?8.3:4.25);
                if(machine)eye=eye+Axis(body,{0,1,0})*.9;
                const auto up=walk.surface.body.Up(eye);
                auto ground=earth.Floor(eye);
                if(!ground)ground=walk.surface.RadialContact(eye);
                if(ground)eye=eye+up*std::max(0.,.32-EarthGeo::Dot(eye-*ground,up));
                Place(f,eye);
            }
            f.head.q=FromMatrix(look).q;
            Guard(f,club.campus);
            return;
        }
        const float sn=std::sin(s.yaw),cs=std::cos(s.yaw);
        const auto last=walk;
        if(!climbing)walk.Move((c.x*cs+c.y*sn)*dt*3.6,(c.y*cs-c.x*sn)*dt*3.6);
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
        eyeHeight=std::min(1.62,eyeHeight+dt*2.35);
        const auto look=XMMatrixRotationRollPitchYaw(s.pitch,s.yaw,0)*walk.Basis();
        f.head.q=FromMatrix(look).q;Place(f,ground+walk.up*eyeHeight);
        if(!room&&!tree.Active()){
            const auto before=f.head.p;
            Guard(f,club.campus);
            if(Length(Sub(before,f.head.p))>0.f)walk.Locate(walk.surface.body.Surface(Eye(f)));
        }
        if((tree.Active()||!room)&&Climb(f,c,dt,club,models,float(ground.y))){hide();return;}
        if(!room&&!pavement&&!climbing&&dt>0.f){
            const auto step=last.origin-walk.origin;
            const double distance=step.Length();
            stride+=distance;
            if(stride>=.72&&distance>0.){
                stride=std::fmod(stride,.72);
                leftFoot=!leftFoot;
                const auto side=walk.right*double(cs)-walk.forward*double(sn);
                earth.Footstep(ground+side*(leftFoot?-.105:.105),step*(1./distance),distance/dt);
            }
        }else stride=0.;
        const bool equipped=!room&&connected&&s.tool==Coop::Tool::MatterGun;
        const bool shoot=s.Shoot(c,f.time,equipped&&!c.use);
        if(room||!connected){hide();return;}
        const auto eye=Eye(f);
        if(s.tool==Coop::Tool::Shovel){
            const auto aim=XMMatrixRotationRollPitchYaw(std::clamp(s.pitch+swing.pitch+.16f,-1.4f,1.55f),
                s.yaw+swing.yaw,0)*walk.Basis();
            const auto forward=Axis(aim,{0,0,1}),right=Axis(aim,{1,0,0});
            const auto edge=eye-walk.up*.34+right*.17+forward*1.43;
            club.ShowBlade(id,edge,aim);
            blade.Sweep(earth,edge,right,forward,walk.up,dt);
        }else if(equipped){
            hide();
            // Capacites SCORIA is authored around the optic, with a glove.
            const auto grip=eye+Axis(look,{.145f,-.19f,.35f});
            const auto muzzle=grip+Axis(look,{0,.052f,.230f});
            models.muzzle=muzzle;
            models.hands[1]=Pose{CoopClub::Position(muzzle),f.head.q};
            models.projector=static_cast<SoilProjectorMode>(1u+s.material);
            if(shoot){
                Matter::SoilHistory material{};
                switch(models.projector){
                case SoilProjectorMode::Snow:material.snowFraction=1.;break;
                case SoilProjectorMode::Moss:material.mossFraction=1.;break;
                case SoilProjectorMode::Water:material.waterFraction=1.;break;
                default:material.forgivingMudFraction=1.;break;
                }
                earth.Project(muzzle,Axis(look,{0,0,1}),material,s.Rate());
            }
        }else hide();
    }
    std::wstring Label()const{
        if(!connected)return L"manette ?";
        if(state.vehicle==Coop::MunicipalSlot)return state.municipalLook?L"Municipale 1992 - regard":L"Municipale 1992 - outils";
        if(state.vehicle==Coop::SpxSlot)return L"Sea-Doo SPX 1994";
        if(state.vehicle)return *state.vehicle?L"Big Red":L"FourTrax";
        if(UsingHands())return L"grimpe";
        if(state.tool==Coop::Tool::MatterGun){
            constexpr const wchar_t* guns[]={L"SCORIA boue",L"SCORIA neige",L"SCORIA eau",L"SCORIA mousse"};
            return std::wstring(guns[state.material])+L" "+std::to_wstring(100*state.Rate())+L"%";
        }
        return state.tool==Coop::Tool::Shovel?L"pelle":L"mains";
    }
};

LoopResult RunCouch(std::atomic<bool>& stop,std::atomic<bool>& frameSeen,HWND window,InputSystem& input,
                    SceneData& scene,WorldRegistry& world,JobSystem& jobs,RenderContributions contributions,
                    BuildingCampus& campus,TerrBenchFlora& flora,BetaVehicleManager& vehicles,SurfaceSupply& soil,
                    AtmosphereSettings atmosphere,MaterialProfiles& materials,const std::filesystem::path& profileFolder){
    bool split=couchMenu.split;
    unsigned count=split?2u:1u;
    // Place the shared machines on the yard surface before the first proximity test.
    DiagnosticLine("coop startup=yard\r\n");
    FrameInput initialYardFrame{};
    vehicles.TickLocal(Coop::SpxSlot,initialYardFrame,{},false);
    vehicles.TickLocal(Coop::MunicipalSlot,initialYardFrame,{},false);
    DiagnosticLine("coop startup=club\r\n");
    CoopClub club(scene,world,campus,profileFolder);
    std::array<CouchController,2> players{};
    players[0].state.vehicle=0u;
    players[1].state.vehicle=1u;
    if(scene.forestPopulation){
        players[0].tree.Bind(scene,world);
        players[1].tree=players[0].tree;
    }
    for(auto& player:players)player.state.material=unsigned(couchMenu.material);
    DiagnosticLine(split?"coop players=2 output=desktop earth=1 vehicles=fourtrax,bigred,spx,municipal\r\n":"coop players=1 output=desktop earth=1 vehicles=fourtrax,bigred,spx,municipal\r\n");
    PostMessageW(window,OutputWindowMessage,1,0);
    DesktopOutput screen;
    Graphics graphics;
    DiagnosticLine("coop startup=dx12\r\n");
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
    auto configure=[&](bool switchViews=false){
        width=split?(screen.Width()+1)/2:screen.Width();height=screen.Height();
        OutputSurface out{};out.width=width;out.height=height;out.viewCount=count;out.desktop=true;out.couch=true;
        out.format=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        for(unsigned i=0;i<DesktopOutput::BufferCount;++i){
            out.colors.push_back(split?screen.Views():screen.Color(i));
            if(split)out.splitBackBuffers.push_back(screen.Color(i));
        }
        out.depths.push_back(screen.Depth());
        if(switchViews){
            graphics.SwitchDesktopViews(out);
            return;
        }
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
    DiagnosticLine("coop startup=terrain\r\n");
    soil.Prime(graphics,world,{spawn.x,spawn.y,spawn.z},projection());
    LiveCapture capture(AssetPath(L"input.ini"),L"");
    std::array<ULONGLONG,XUSER_MAX_COUNT> probeAt{};
    Coop::Seats seats;
    if(!split)seats.port[0]=couchMenu.port;
    std::array<std::optional<VehicleGrassContact>,Coop::VehicleCount> grass;
    for(auto& player:players)player.walk.surface={campus.Territory().Body(),TerritorialCatalog::Side*.5};
    if(scene.forestPopulation)for(unsigned i=0;i<grass.size();++i)
        if(i!=Coop::SpxSlot)grass[i].emplace(scene.forestPopulation);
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
            const int choice=PauseCouch(window,stop);
            if(choice){
                const int code=choice-1000;
                if((code/2)%4!=couchMenu.material||(code/8)%5!=couchMenu.profile){
                    couchMenu.restart=choice;
                    break;
                }
                if(bool(code%2)!=split){
                    couchMenu.split=split=bool(code%2);
                    count=split?2u:1u;
                    if(split)players[1].state.Rejoin(players[0].state);
                    seats.flipped=false;
                    seats.port[1]=-1;
                    // Keep the old DSV alive until the graphics queues drain.
                    Microsoft::WRL::ComPtr<ID3D12Resource> oldDepth=screen.Depth();
                    screen.SetSplit(split);
                    configure(true);
                    DiagnosticLine(split?"coop views=2 terrain=kept\r\n":"coop views=1 terrain=kept\r\n");
                }
            }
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
            // Read the other seat immediately before boarding so simultaneous
            // presses cannot give two controllers the same vehicle.
            const auto occupied=split?players[1u-i].state.vehicle:std::nullopt;
            player.Step(i,vehicles,f,commands[i],float(dt),club,lens,frame.couchHands[i],occupied);
            f.farClipMeters=OasisWorldFarMeters;
            frame.eyes[i]=f.head.p;frame.worldEyes[i]=CouchController::Eye(f);
            sound.listeners[seats.Side(i)]={frame.worldEyes[i],CouchController::Axis(Matrix(f.head),{1,0,0}),
                !player.state.vehicle&&Playfield::Interior(club.Local(player.walk.origin))};
            const auto view=XMMatrixInverse(nullptr,Matrix(f.head));
            const auto vp=view*XMMatrixPerspectiveFovLH(2.f*std::atan(lens.y),aspect,f.SceneFarZ(),f.SceneNearZ());
            XMStoreFloat4x4(&frame.vp[i],vp);
            XMStoreFloat4x4(&frame.inverseVP[i],XMMatrixInverse(nullptr,vp));
            frame.fov[i]={-std::atan(lens.x),std::atan(lens.x),std::atan(lens.y),-std::atan(lens.y)};
            if(!i)frame.input=f;
        }
        // A vehicle advances once per frame, even when its driver changes
        // or only one view is active. Parked engines and the auger keep running.
        for(unsigned slot=0;slot<Coop::VehicleCount;++slot){
            const bool driven=players[0].state.vehicle==slot||(split&&players[1].state.vehicle==slot);
            if(!driven)vehicles.TickLocal(slot,frame.input,{},false);
            if(slot<grass.size()&&grass[slot])grass[slot]->Tick(campus.Territory(),vehicles.LocalWheels(slot),frame.input.targetDisplayTime,
                [&](uint32_t id,auto contacts){return graphics.CrushContinentalGrass(id,contacts);});
        }
        auto bark=players[0].tree.ForestSpomTargets();
        if(split){
            const auto b=players[1].tree.ForestSpomTargets();
            bark={bark[0]?bark[0]:bark[1],b[0]?b[0]:b[1]};
        }
        graphics.SetForestSpomTargets(bark);
        club.Tick(graphics,frame,commands,dt,clock);
        if(!split)frame.worldEyes[1]=frame.worldEyes[0];
        const auto left=seats.Side(0),right=seats.Side(1);
        auto label=[&](unsigned i){return std::wstring(i?L"J2 ":L"J1 ")+players[i].Label();};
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
        screen.Present(true);
        if(submitted==1)DiagnosticLine("coop first_frame=presented\r\n");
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
