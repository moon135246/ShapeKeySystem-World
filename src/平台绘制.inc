// Same art, key colours and hit-test rectangle as the standalone panel.
// The Hub owns its title, side rail, borders, keyboard hint and close control.
void drawHubPanel(HDC dc,RECT invalid){
    using namespace skin;
    const auto& tone=panelColors();
    const auto& a=geometry;
    const int x=a.keyX(),right=a.right(),cut=a.cut;
    auto textAt=[&](int x,int y,int width,int height,const wchar_t* text,HFONT f,COLORREF color){
        type(dc,logical(x,y,width,height),text,f,color);
    };
    if(invalid.top<px(104)){
        fill(dc,logical(0,0,a.width+2,69),tone.header);
        {
            using namespace Gdiplus;
            Graphics g(dc);g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.ScaleTransform(dpi/96.f,dpi/96.f);
            LinearGradientBrush head(Point(0,0),Point(cut,0),appearance.panelLight()?Color(220,232,255):Color(26,44,57),rgb(tone.header));
            g.FillRectangle(&head,0,0,cut,69);
            g.TranslateTransform((cut-203)*.5f-4,0.f);
            drawRose(g);
        }
        if(!appearance.panelLight())line(dc,px(5),px(4),px(cut-9),px(4),tone.edge);
        line(dc,px(cut),px(12),px(cut),px(57),tone.edge);
        int left=(cut-203)/2+57;
        if(pageManaged)textAt(left+2,11,138,16,pageEnglish?L"MONSTER HUNTER":L"World ShapeKeys",brandFont,tone.brass);
        textAt(left,pageManaged?26:30,145,33,L"世界形态键"_ui,titleFont,tone.ink);
        glyph(dc,Glyph::Shield,px(x),px(12),px(15),tone.muted);
        textAt(x+20,7,a.narrowHeader()?31:55,25,outfit&&outfit->savePreview?
               (a.narrowHeader()?L"存档"_ui:L"存档预览"_ui):(a.narrowHeader()?L"装备"_ui:L"当前装备"_ui),smallFont,tone.muted);
        glyph(dc,Glyph::Book,px(x),px(42),px(15),tone.muted);
        if(activeTab!=TabFace)
            textAt(x+20,37,right-x-20,25,L"下方可切换编辑角色，表情镜只显示我的猎人"_ui,smallFont,tone.muted);
        else textAt(x+20,37,a.narrowHeader()?31:55,25,a.narrowHeader()?L"方案"_ui:L"角色方案"_ui,smallFont,tone.muted);
        line(dc,0,px(69),px(a.width+1),px(69),tone.ochre);
    }
    if(invalid.top<px(a.bodyEnd+2)&&invalid.bottom>px(104)){
        line(dc,px(cut),px(115),px(cut),px(a.bodyEnd),tone.rule);
        textAt(15,108,13,23,L"◆",smallFont,tone.brass);
        textAt(28,108,78,23,L"面部区域"_ui,headingFont,tone.ink);
        textAt(cut-98,108,15,23,L"✧",strongFont,live.mode=="auto"&&live.face?tone.jade:tone.soft);
        textAt(x,108,13,23,L"◆",smallFont,tone.brass);
        textAt(x+13,108,140,23,L"形态键"_ui,headingFont,tone.ink);
        auto face=faceRect();RECT intersect{},dial=logical(0,130,cut,a.bodyEnd-179);
        if(IntersectRect(&intersect,&dial,&invalid)){
            {
                using namespace Gdiplus;
                Graphics g(dc);g.SetSmoothingMode(SmoothingModeAntiAlias);
                // Align original portrait [32,191,154,154] with the new square.
                g.TranslateTransform(float(face.left),float(face.top));
                g.ScaleTransform((face.right-face.left)/154.f,(face.bottom-face.top)/154.f);
                g.TranslateTransform(-32.f,-191.f);
                drawDial(g);
            }
            if(portrait)portrait->draw(dc,face,zoneForCategory(sel(Category)),hoverZone);
        }
        auto search=logical(x,134,right-116-x,25);fill(dc,search,tone.field);border(dc,search,tone.edge);
        textAt(x+8,134,65,25,L"⌕  搜索键名"_ui,smallFont,tone.muted);
    }
    auto weight=logical(15,a.weightY,right-15,59);
    fill(dc,weight,tone.card);border(dc,weight,tone.edge);
    if(appearance.panelLight())fill(dc,logical(15,a.weightY,2,59),tone.brass);
    textAt(27,a.weightY+4,80,25,L"当前形态键"_ui,smallFont,tone.muted);
    if(expanded)line(dc,px(15),px(a.advancedY),px(right),px(a.advancedY),tone.rule);
    if(diagnostic&&invalid.bottom>=px(a.advancedY))drawNetwork(dc);
}
