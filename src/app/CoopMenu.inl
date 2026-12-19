// Runs on the window thread, before asset loading or the startup watchdog.
#pragma comment(lib,"gdi32.lib")
struct CouchMenu {
    bool split{};
    int port{-1},material{},profile{},restart{};
    bool paused{};
    int initialProfile{},initialMaterial{};
    // A confirmed reset restarts the executable after clean shutdown, so
    // terrain, airborne parcels, GPU residency and player state all reset.
    int Choice()const{return 1000+int(split)+2*material+8*profile+40*(port+1);}
    static void Show(HWND window){
        // The launcher's first ShowWindow may inherit a hidden/minimized
        // startup state. Display the loading surface before starting DX12.
        ShowWindow(window,SW_SHOWNORMAL);
        SetWindowPos(window,HWND_TOP,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_SHOWWINDOW);
        SetForegroundWindow(window);
        InvalidateRect(window,nullptr,FALSE);
        UpdateWindow(window);
    }
    bool Restore(HWND window){
        wchar_t value[12]{};
        if(!GetEnvironmentVariableW(L"OASIS_NEW_MATCH",value,12)&&
           !GetEnvironmentVariableW(L"OASIS_FLAT_CHOICE",value,12))return false;
        const int code=_wtoi(value)-1000;
        if(code<0||code>=200)return false;
        split=bool(code%2);material=(code/2)%4;profile=(code/8)%5;port=code/40-1;
        phase=2;Show(window);return true;
    }
    std::atomic<int> phase{}; // 0 DXGI, 1 menu, 2 loading
    void Paint(HWND window)const{
        PAINTSTRUCT ps{};
        const auto dc=BeginPaint(window,&ps);
        RECT area{};GetClientRect(window,&area);
        const int w=area.right,h=area.bottom;
        const auto back=CreateCompatibleDC(dc);
        const auto bmp=CreateCompatibleBitmap(dc,w,h);
        const auto old=SelectObject(back,bmp);
        SetMapMode(back,MM_ANISOTROPIC);
        SetWindowExtEx(back,1920,1080,nullptr);SetViewportExtEx(back,w,h,nullptr);
        SetBkMode(back,TRANSPARENT);
        const auto ink=RGB(13,30,33),accent=RGB(251,188,61),paper=RGB(243,240,215),mint=RGB(141,196,172);
        const auto fill=[&](int x,int y,int width,int height,COLORREF color){
            RECT r{x,y,x+width,y+height};auto brush=CreateSolidBrush(color);
            FillRect(back,&r,brush);DeleteObject(brush);
        };
        const auto label=[&](int x,int y,int size,const wchar_t* s,COLORREF color,int weight=700){
            auto font=CreateFontW(-size,0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
                CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,L"Segoe UI");
            auto prior=SelectObject(back,font);SetTextColor(back,color);SetTextAlign(back,TA_CENTER|TA_TOP);
            TextOutW(back,x,y,s,lstrlenW(s));SelectObject(back,prior);DeleteObject(font);
        };
        fill(0,0,1920,1080,ink);
        fill(0,0,1920,14,accent);
        label(960,149,32,L"M O N T R \u00c9 A L     /     1 9 9 4",mint);
        label(960,178,195,L"OASIS",paper,900);
        label(960,424,38,paused&&(profile!=initialProfile||material!=initialMaterial)?L"NOUVELLE PARTIE":paused?L"SOLO  /  SPLIT     +     Terrain conserv\u00e9":L"Le huit de boue   \u00b7   Les dunes   \u00b7   Le club",mint,500);
        if(phase.load()==1){
            for(int i=0;i<2;++i){
                const bool active=split==bool(i);
                const int x=490+480*i;
                fill(x,567,460,166,active?accent:RGB(35,62,62));
                label(x+230,580,64,i?L"SPLIT":L"SOLO",active?ink:paper,900);
                label(x+230,665,29,i?L"FourTrax  +  Big Red":L"FourTrax",active?ink:mint,600);
            }
            constexpr const wchar_t* names[]={L"Boue",L"Neige",L"Eau",L"Mousse"};
            constexpr const wchar_t* modes[]={L"Complet",L"Sans immeuble",L"Sans arbres",L"Sans v\u00e9g\u00e9tation",L"Terrain et v\u00e9hicules"};
            label(960,799,32,paused?L"A  Appliquer      B  Reprendre      X / Y  Nouvelle partie":L"Stick ou croix pour choisir      A  Jouer      B  Quitter",paper,500);
            if(paused&&(profile!=initialProfile||material!=initialMaterial))label(960,958,30,L"A effacera le terrain pour changer le profil ou la mati\u00e8re",accent);
            label(960,888,28,(std::wstring(L"X   MatterGun   /   ")+names[material]+L"                Y   Test   /   "+modes[profile]).c_str(),mint,500);
        }else{
            label(960,609,48,split?L"SPLIT    /    2 JOUEURS":L"SOLO    /    1 JOUEUR",accent);
            label(960,720,34,L"Chargement de l'\u00eele de Montr\u00e9al\u2026",paper,500);
        }
        BitBlt(dc,0,0,w,h,back,0,0,SRCCOPY);
        SelectObject(back,old);DeleteObject(bmp);DeleteDC(back);EndPaint(window,&ps);
    }
    bool Choose(HWND window,std::atomic<bool>* stop=nullptr){
        phase=1;Show(window);
        std::array<WORD,XUSER_MAX_COUNT> prior{};
        bool armed=false;
        for(;;){
            if(stop&&stop->load())return false;
            MSG msg{};
            while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){
                if(msg.message==WM_QUIT||msg.message==WM_CLOSE)return false;
                TranslateMessage(&msg);DispatchMessageW(&msg);
            }
            const bool focus=GetForegroundWindow()==window;
            const auto down=[&](int key){return focus&&(GetAsyncKeyState(key)&0x8000);};
            bool first=down(VK_LEFT)||down(VK_UP),second=down(VK_RIGHT)||down(VK_DOWN);
            bool play=down(VK_RETURN),cancel=down(VK_ESCAPE);
            for(DWORD i=0;i<XUSER_MAX_COUNT;++i){
                XINPUT_STATE pad{};
                if(XInputGetState(i,&pad)!=ERROR_SUCCESS){prior[i]=0;continue;}
                const auto& g=pad.Gamepad;
                const WORD pressed=WORD(g.wButtons&~prior[i]);prior[i]=g.wButtons;
                if(!focus)continue;
                first|=(g.wButtons&(XINPUT_GAMEPAD_DPAD_LEFT|XINPUT_GAMEPAD_DPAD_UP))||g.sThumbLX< -17000||g.sThumbLY>17000;
                second|=(g.wButtons&(XINPUT_GAMEPAD_DPAD_RIGHT|XINPUT_GAMEPAD_DPAD_DOWN))||g.sThumbLX>17000||g.sThumbLY< -17000;
                if(armed&&(pressed&XINPUT_GAMEPAD_X)){material=(material+1)%4;InvalidateRect(window,nullptr,FALSE);}
                if(armed&&(pressed&XINPUT_GAMEPAD_Y)){profile=(profile+1)%5;InvalidateRect(window,nullptr,FALSE);}
                if(pressed&XINPUT_GAMEPAD_A){play=true;port=int(i);}
                cancel|=(pressed&XINPUT_GAMEPAD_B)!=0;
            }
            if(first!=second&&split!=second){split=second;InvalidateRect(window,nullptr,FALSE);}
            if(armed&&cancel)return false;
            if(armed&&play){
                phase=2;InvalidateRect(window,nullptr,FALSE);UpdateWindow(window);return true;
            }
            armed=focus;
            MsgWaitForMultipleObjects(0,nullptr,FALSE,12,QS_ALLINPUT);
        }
    }
};
CouchMenu couchMenu;
// A flip-model DXGI back buffer cannot be painted directly with GDI.
// While gameplay is paused this window owns its message loop on the renderer.
static LRESULT CALLBACK PauseProc(HWND w,UINT msg,WPARAM a,LPARAM b){
    auto* menu=reinterpret_cast<CouchMenu*>(GetWindowLongPtrW(w,GWLP_USERDATA));
    if(menu&&msg==WM_PAINT){menu->Paint(w);return 0;}
    return DefWindowProcW(w,msg,a,b);
}
static int PauseCouch(HWND parent,std::atomic<bool>& stop){
    CouchMenu menu;
    menu.split=couchMenu.split;menu.profile=couchMenu.profile;menu.material=couchMenu.material;
    menu.paused=true;menu.initialProfile=menu.profile;menu.initialMaterial=menu.material;
    WNDCLASSW wc{};wc.lpfnWndProc=PauseProc;wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=L"OASIS.Rematch";
    if(!RegisterClassW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return 0;
    RECT r{};GetWindowRect(parent,&r);
    HWND popup=CreateWindowExW(WS_EX_TOOLWINDOW,wc.lpszClassName,L"OASIS",WS_POPUP,
        r.left,r.top,r.right-r.left,r.bottom-r.top,parent,nullptr,wc.hInstance,nullptr);
    if(!popup)return 0;
    SetWindowLongPtrW(popup,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(&menu));
    const bool reset=menu.Choose(popup,&stop);
    DestroyWindow(popup);SetForegroundWindow(parent);
    return reset?menu.Choice():0;
}
