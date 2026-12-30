  // The window as it looks, to a .bmp (the inspector pictures in .build/interaction/).
  void captureEditorWindow(const fs::path& file, HWND popup = nullptr){
    if (popup) {
      RECT rect{};
      GetClientRect(popup, &rect);
      HDC screen = GetDC(popup), dc = CreateCompatibleDC(screen);
      HBITMAP bitmap = CreateCompatibleBitmap(screen, rect.right, rect.bottom);
      HGDIOBJ old = SelectObject(dc, bitmap);
      const bool painted = PrintWindow(popup, dc, PW_CLIENTONLY | PW_RENDERFULLCONTENT) != FALSE;
      SelectObject(dc, old);
      BITMAPINFO info{};
      info.bmiHeader = {sizeof(BITMAPINFOHEADER), rect.right, -rect.bottom, 1, 32};
      std::vector<char> bits(size_t(rect.right) * size_t(rect.bottom) * 4);
      const int rows = GetDIBits(dc, bitmap, 0, UINT(rect.bottom), bits.data(), &info, DIB_RGB_COLORS);
      DeleteObject(bitmap);
      DeleteDC(dc);
      ReleaseDC(popup, screen);
      if (!painted || rows != rect.bottom) throw std::runtime_error("Could not capture the manager");
      fs::create_directories(file.parent_path());
      std::ofstream out(file, std::ios::binary);
      BITMAPFILEHEADER header{};
      header.bfType = 0x4D42;
      header.bfOffBits = sizeof(header) + sizeof(info.bmiHeader);
      header.bfSize = header.bfOffBits + DWORD(bits.size());
      out.write(reinterpret_cast<const char*>(&header), sizeof(header));
      out.write(reinterpret_cast<const char*>(&info.bmiHeader), sizeof(info.bmiHeader));
      out.write(bits.data(), std::streamsize(bits.size()));
      if (!out) throw std::runtime_error("Could not write the manager picture");
      return;
    }
    const bool shown=IsWindowVisible(window);if(!shown)ShowWindow(window,SW_SHOWNOACTIVATE);relayout();
    RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_UPDATENOW|RDW_ALLCHILDREN);
    RECT r{};GetClientRect(window,&r);HDC screen=GetDC(window),dc=CreateCompatibleDC(screen);auto bitmap=CreateCompatibleBitmap(screen,r.right,r.bottom);auto old=SelectObject(dc,bitmap);
    PrintWindow(window,dc,PW_CLIENTONLY|PW_RENDERFULLCONTENT);
    BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=r.right;info.bmiHeader.biHeight=-r.bottom;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
    std::vector<char> bits(size_t(r.right)*size_t(r.bottom)*4);SelectObject(dc,old);GetDIBits(dc,bitmap,0,UINT(r.bottom),bits.data(),&info,DIB_RGB_COLORS);
    // Headless, no engine draws the 3D pane: leave its columns out (the plan and the inspector stay).
    if(viewport&&!engineLive){RECT v{};GetWindowRect(viewport,&v);MapWindowPoints(nullptr,window,reinterpret_cast<POINT*>(&v),2);
     const int cut0=std::clamp(int(v.left)-4,0,int(r.right)),cut1=std::clamp(int(v.right)+4,cut0,int(r.right)),width=int(r.right)-(cut1-cut0);
     // The toolbar rows above the panes go too, so no button is cut in half.
     const int top=std::clamp(int(v.top)-8,0,int(r.bottom)),height=int(r.bottom)-top;
     if(cut1>cut0&&width>0&&height>0){std::vector<char> kept(size_t(width)*size_t(height)*4);
      for(int y=0;y<height;++y){const char* row=bits.data()+size_t(y+top)*size_t(r.right)*4;char* out=kept.data()+size_t(y)*size_t(width)*4;
       std::memcpy(out,row,size_t(cut0)*4);std::memcpy(out+size_t(cut0)*4,row+size_t(cut1)*4,size_t(int(r.right)-cut1)*4);}
      bits=std::move(kept);r.right=width;r.bottom=height;info.bmiHeader.biWidth=width;info.bmiHeader.biHeight=-height;}}
    fs::create_directories(file.parent_path());std::ofstream out(file,std::ios::binary);BITMAPFILEHEADER head{};head.bfType=0x4D42;head.bfOffBits=sizeof(BITMAPFILEHEADER)+sizeof(BITMAPINFOHEADER);head.bfSize=DWORD(head.bfOffBits+bits.size());
    out.write(reinterpret_cast<const char*>(&head),sizeof head);out.write(reinterpret_cast<const char*>(&info.bmiHeader),sizeof info.bmiHeader);out.write(bits.data(),std::streamsize(bits.size()));
    DeleteObject(bitmap);DeleteDC(dc);ReleaseDC(window,screen);if(!shown)ShowWindow(window,SW_HIDE);
  }
  // Map format 2 in the Builder (--editing-test; docs/Systems/map-format.md): the inspector's
  // named rows (add, edit, remove, labels from the guide), named fields kept through moves,
  // copies, undo/redo and save/reopen, the index leaving FORMAT and PREFAB blocks alone, and
  // Make prefab / Place prefab, with the engine checking every step it can.
  void verifyFormatTwo() {
    auto require=[](bool okay,const std::string& message){if(!okay)throw std::runtime_error("Format 2 regression: "+message);};
    std::ofstream report(root/L"native-editor-format-test.txt");
    NativeDocument blank;blank.newCampaign("Format two");blank.addRoom("Room");
    adoptDocument(std::move(blank),{},true);autoDressingEnabled=false;
    require(namedLabels.count("tint")&&namedLabels.count("frozen")&&namedLabels.count("faction"),"the guide's named-field labels were not read");
    remember();doc.addOnLayer({"FIXTURE","0","24","8","8","0","1.4","0.7","0.75","0","1"},0);publish();
    auto fixture=[&]{return int(doc.records("FIXTURE",0).back());};
    selectRecord(fixture());fillFields(false);
    require(positionalInputs>0&&namedKeys.size()==2&&namedKeys[0]=="attached"&&namedKeys[1]=="+","a prop without named fields offers Attached and the add row, and nothing else");
    captureEditorWindow(root/L".build"/L"interaction"/L"inspector-before.bmp");
    // A map offers its sky and a terminal its words, as empty rows that write nothing until filled in.
    {selectRecord(int(doc.records("MAP",0).front()));fillFields(false);
     const auto row=std::find(namedKeys.begin(),namedKeys.end(),"music");
     require(row!=namedKeys.end()&&label(fieldLabels[positionalInputs+size_t(row-namedKeys.begin())]).find(L"Music level")!=std::wstring::npos,"a map does not offer its music level by name");
     const auto untouched=doc.lines[size_t(record)];apply(true);fillFields(false);
     require(doc.lines[size_t(record)].find("music=")==std::string::npos,"an empty offered row was written: "+untouched);
     const size_t at=positionalInputs+size_t(std::find(namedKeys.begin(),namedKeys.end(),"music")-namedKeys.begin());
     SetWindowTextW(fieldInputs[at],L"0.25");apply(true);fillFields(false);
     require(doc.lines[size_t(record)].find("|music=0.25")!=std::string::npos,"the music row was not written");
     SetWindowTextW(fieldInputs[positionalInputs],L"");apply(true);fillFields(false);
     require(doc.lines[size_t(record)].find("music=")==std::string::npos,"emptying the music row did not take it out");
     // What lies past the edge: a menu pick writes a record the inspector can change, and the engine takes it.
     for(int pick:{1,2,3,4,0}){applyHorizon(pick);require(horizonPick()==pick,"the Map menu does not tick the horizon it just set");require(validateDocument(),"the engine refused what the Map menu put past the edge");
      if(pick==1){require(doc.lines[size_t(record)].rfind("HORIZON|",0)==0&&std::find(namedKeys.begin(),namedKeys.end(),"towers")!=namedKeys.end(),"a cavern is not selected with its rows offered");
       applyHorizon(1);require(doc.records("HORIZON").size()==1,"asking twice wrote two caverns");}}
     report<<"PASS: the Map menu puts woods, a cavern, towers, another world or nothing past the edge, as records the engine reads\n"<<std::flush;
     for(int back=0;back<7;++back)SendMessageW(window,WM_COMMAND,Undo,0);
     selectRecord(fixture());fillFields(false);}   // (FORMAT|2 went in above it: look it up again)
    // Add three fields through the add row, one at a time, as a person would.
    for(const char* text:{"tint=1,0.5,0.5","p.code=1234","name=desk"}){
     SetWindowTextW(fieldInputs.back(),wide(text).c_str());apply(true);fillFields(false);}
    const auto withFields=doc.lines[size_t(record)];
    require(doc.format()==2,"adding a named field did not put FORMAT|2 at the top");
    require(withFields.ends_with("|tint=1,0.5,0.5|p.code=1234|name=desk"),"the add row did not write key=value fields in order: "+withFields);
    require(namedKeys.size()==5&&namedKeys[0]=="tint"&&namedKeys[3]=="attached"&&namedKeys[4]=="+","the inspector does not list the named fields under the record's own");
    require(label(fieldLabels[positionalInputs]).find(L"Tint")!=std::wstring::npos,"the tint row is not labelled from the guide");
    SetWindowTextW(fieldInputs.back(),L"frozen=1");apply(true);fillFields(false);SetWindowTextW(fieldInputs.back(),L"faction=enemy");apply(true);fillFields(false);
    captureEditorWindow(root/L".build"/L"interaction"/L"inspector-after.bmp");
    for(const char* key:{"frozen","faction"})SetWindowTextW(fieldInputs[positionalInputs+size_t(std::find(namedKeys.begin(),namedKeys.end(),key)-namedKeys.begin())],L"");apply(true);fillFields(false);
    report<<"PASS: the add row writes named fields, FORMAT|2 goes in, rows are labelled from the guide\n"<<std::flush;
    // Edit one, empty another (removed), and check the positional fields are untouched.
    SetWindowTextW(fieldInputs[positionalInputs],L"0.2,0.2,1");SetWindowTextW(fieldInputs[positionalInputs+1],L"");apply(true);
    require(doc.lines[size_t(record)].ends_with("|0|1|tint=0.2,0.2,1|name=desk"),"editing and emptying named rows went wrong: "+doc.lines[size_t(record)]);
    report<<"PASS: a named row edits in place; an emptied row is removed\n"<<std::flush;
    // A move, a turn and a copy keep the overrides; a copy drops the name.
    moveSelected(1,0);require(doc.lines[size_t(record)].find("|tint=0.2,0.2,1|name=desk")!=std::string::npos&&NativeDocument::fields(doc.lines[size_t(record)])[3]=="9","a move lost the named fields");
    rotateSelected();require(doc.lines[size_t(record)].find("|tint=0.2,0.2,1|name=desk")!=std::string::npos,"a turn lost the named fields");
    copySelected();const auto copy=doc.lines[size_t(record)];
    require(copy.find("tint=0.2,0.2,1")!=std::string::npos&&copy.find("name=")==std::string::npos,"a copy should keep the tint and drop the name: "+copy);
    report<<"PASS: move, turn and copy keep named fields; a copy leaves the name behind\n"<<std::flush;
    // Undo and redo step through the named edits exactly.
    const auto now=doc.text();SendMessageW(window,WM_COMMAND,Undo,0);const auto undone=doc.text();SendMessageW(window,WM_COMMAND,Redo,0);
    require(undone!=now&&doc.text()==now,"undo/redo did not restore the named edits exactly");
    report<<"PASS: undo and redo restore named edits exactly\n"<<std::flush;
    // FORMAT and a prefab block are no map's records: the index and the tools leave them.
    {const auto onTwo=doc.onMap(2);require(doc.records("FORMAT").empty()&&std::none_of(onTwo.begin(),onTwo.end(),[&](size_t i){return doc.lines[i].starts_with("FORMAT");}),"FORMAT|2 was indexed as a record of map 2");}
    // Make a prefab of the two desks and place it twice.
    const auto fixturesBefore=doc.records("FIXTURE",0).size();
    selectedRecords.clear();for(auto i:doc.records("FIXTURE",0))selectedRecords.push_back(int(i));record=selectedRecords.back();
    require(makePrefab(),"Make prefab refused two desks");
    require(doc.records("FIXTURE",0).size()==fixturesBefore-2&&doc.records("PREFAB_PLACE",0).size()==1,"Make prefab did not turn the desks into one PREFAB_PLACE");
    bool block=false;for(const auto& line:doc.lines)block|=line.starts_with("PREFAB|prefab_1");require(block,"no PREFAB block was written");
    for(auto i:doc.records("FIXTURE"))require(NativeDocument::fields(doc.lines[i])[1]!="@","a prefab's own line was indexed as a record");
    require(placePrefab()&&doc.records("PREFAB_PLACE",0).size()==2,"Place prefab did not add a second placement");
    const auto a=NativeDocument::fields(doc.lines[doc.records("PREFAB_PLACE",0)[0]]),b=NativeDocument::fields(doc.lines[doc.records("PREFAB_PLACE",0)[1]]);
    require(a.size()==8&&b.size()==8&&a[7]!=b[7],"two placements of a named prefab need different prefixes");
    rotateSelected();require(std::abs(number(NativeDocument::fields(doc.lines[size_t(record)])[6],0)-1.5708f)<.001f,"R did not turn the placement a quarter");
    require(validateDocument(),"the engine refused the document with named fields and two prefab placements");
    report<<"PASS: Make prefab writes a PREFAB block and a PREFAB_PLACE; Place prefab adds another with its own prefix; R turns it; the engine reads it\n"<<std::flush;
    // Undo takes Make prefab back in one step.
    SendMessageW(window,WM_COMMAND,Undo,0);SendMessageW(window,WM_COMMAND,Undo,0);SendMessageW(window,WM_COMMAND,Undo,0);
    require(doc.records("PREFAB_PLACE",0).empty()&&doc.records("FIXTURE",0).size()==fixturesBefore,"undoing Make prefab did not bring the desks back");
    SendMessageW(window,WM_COMMAND,Redo,0);SendMessageW(window,WM_COMMAND,Redo,0);SendMessageW(window,WM_COMMAND,Redo,0);
    // Save and reopen keep every byte.
    auto folder=session/L"format";fs::create_directories(folder);const auto file=folder/L"format-two.rmc";const auto before=doc.text();
    saveTo(file);NativeDocument reopened;reopened.open(file);
    require(reopened.text()==before,"save/reopen changed the text of a format 2 map");
    // An unknown key survives the inspector untouched.
    remember();doc.addOnLayer({"CLUTTER","0","0","5","5","-999","0","future.key=7"},0);publish();selectRecord(int(doc.records("CLUTTER",0).back()));fillFields(false);
    require(namedKeys.size()>=2&&namedKeys[0]=="future.key",std::string("an unknown key is not listed"));
    SetWindowTextW(fieldInputs[0],L"1");apply(true);
    require(doc.lines[size_t(record)].ends_with("|future.key=7"),"editing a record lost an unknown key: "+doc.lines[size_t(record)]);
    require(validateDocument(),"the engine refused an unknown key it should keep");
    report<<"PASS: save/reopen is exact; an unknown key is listed, kept through edits, and accepted by the engine\n"<<std::flush;
    // A pickup that comes back: said in words, placed with the tool's list, and gone from the record at Never.
    {SendMessageW(window,WM_COMMAND,ToolBase+30,0);SendMessageW(pickupBackList,CB_SETCURSEL,0,0);const auto had=doc.records("PICKUP",0).size();gesture(5,9,5,9);
     require(doc.records("PICKUP",0).size()==had+1,"the Health & ammo tool left nothing");
     require(doc.lines[doc.records("PICKUP",0).back()].find("respawn")==std::string::npos,"Never wrote a respawn=");
     SendMessageW(pickupBackList,CB_SETCURSEL,3,0);gesture(7,9,7,9);const auto timed=doc.lines[doc.records("PICKUP",0).back()];
     require(timed.ends_with("|respawn=300"),"Comes back after 5 minutes was not written: "+timed);
     SendMessageW(pickupBackList,CB_SETCURSEL,0,0);
     selectRecord(int(doc.records("PICKUP",0).back()));fillFields(false);
     const auto row=size_t(std::find(namedKeys.begin(),namedKeys.end(),"respawn")-namedKeys.begin());require(row<namedKeys.size(),"a picked pickup does not offer Comes back");
     require(label(fieldLabels[positionalInputs+row]).find(L"Comes back")!=std::wstring::npos,"the respawn row is not labelled from the guide");
     for(const auto& wait:pickupWaits()){const auto d=dialFor("PICKUP",-1,"","respawn",wait.first,L"Comes back (seconds)");require(d.mode==Dial::Choice&&d.choices.size()==pickupWaits().size(),"a wait from the list is not shown in words: "+wait.first);}
     require(dialFor("PICKUP",-1,"","respawn","45",L"Comes back (seconds)").mode!=Dial::Choice,"a time of their own must stay a number");
     SetWindowTextW(fieldInputs[positionalInputs+row],L"45");apply(true);fillFields(false);require(doc.lines[size_t(record)].ends_with("|respawn=45"),"a typed wait was not kept");
     copySelected();require(doc.lines[size_t(record)].ends_with("|respawn=45"),"a copy lost its wait");
     fillFields(false);SetWindowTextW(fieldInputs[positionalInputs+row],L"");apply(true);require(doc.lines[size_t(record)].find("respawn")==std::string::npos,"Never left respawn= in the record");
     require(validateDocument(),"the engine refused a pickup that comes back");
     report<<"PASS: Comes back is offered in words, placed by the tool, typed, copied, and taken out by Never\n"<<std::flush;}
    // The December fields: each offered on its record in words from the guide, kept as picked, and taken by the engine.
    {struct Ask{std::vector<std::string> record;const char* key;const wchar_t* title;const char* value;bool words;};
     const std::vector<Ask> asks{{{"CREATURE","0","0","6","6","0"},"throws",L"Throws things","often",true},{{"ACTOR","0","guard_clock","4","1.7","0","0","0"},"armor",L"Armor","yes",true},{{"CLUTTER","0","0","6","7","-999","0"},"battered",L"Battered","2",true},
      {{"CLUTTER","0","0","6","7","-999","0"},"attached",L"Attached","firm",true},{{"FIXTURE","0","7","6","7","0","1","1","1","0","1"},"attached",L"Attached","yes",true},
      {{"DOOR","0","6","7","6.5","0","0","0","1","0","0"},"boards",L"Boarded up","3",true},
      {{"DOOR","0","6","7","6.5","0","0","0","0","0","0"},"height",L"Leaf height","5",true},
      {{"ZONE","0","2","2","6","6","DOCK","0","3"},"dry",L"Dry room","yes",true},{{"ZONE","0","2","2","6","6","DOCK","0","3"},"flood",L"Floods when","sea_in",false},{{"ZONE","0","2","2","6","6","DOCK","0","3"},"floodtime",L"Takes this long","45",false},
      {{"WATER","0","2","2","6","6","-1","-0.05"},"current",L"Current","1.4",true},{{"WATER","0","2","2","6","6","-1","-0.05"},"heading",L"Runs toward","90",true},
      {{"PRIM","0","ladder","7","7","0","0.5","0.3","3","0","8"},"rails",L"","both",true},
      {{"# EDITOR_FILM","0","look_here","5","5","1.6","0","0","2","7","5","1.6","0","0","0"},"when",L"Only when this is on","lever",false},
      {{"# EDITOR_FILM","0","closer","5","5","1.6","0","0","2","7","5","1.6","0","0","0"},"zoomto",L"","1.8",true},{{"# EDITOR_FILM","0","barless","5","5","1.6","0","0","2","7","5","1.6","0","0","0"},"bars",L"","no",true}};
     for(const auto& ask:asks){const std::string what=ask.record[0]+" "+ask.key,was=doc.text();remember();doc.addOnLayer(ask.record,0);
      // Nobody stands about without a clock and somewhere to be, and the engine is right to say so.
      if(ask.record[0]=="ACTOR"){doc.addOnLayer({"TIMED_SEQUENCE","0","guard_clock","guard_clock_done","0","0","24","24","-100","100","60000","60000","0","0","0","0","1","1"},0);for(const char* t:{"0","60000"})doc.addOnLayer({"ACTOR_KEY","0","0",t,"6","6","0","0","0","0","-1"},0);}
      publish();selectRecord(int(doc.records(ask.record[0],0).back()));fillFields(false);
      const auto row=size_t(std::find(namedKeys.begin(),namedKeys.end(),ask.key)-namedKeys.begin());require(row<namedKeys.size(),what+" is not offered");const auto said=label(fieldLabels[positionalInputs+row]);
      require(said.find(L"newer build")==std::wstring::npos&&said.find(ask.title)!=std::wstring::npos,what+" is not labelled from the guide");
      if(ask.words){const auto d=dialFor(ask.record[0],-1,"",ask.key,ask.value,L"");require(d.mode==Dial::Choice&&std::any_of(d.choices.begin(),d.choices.end(),[&](auto& c){return c.first==ask.value;}),what+" is not offered in words");}
      SetWindowTextW(fieldInputs[positionalInputs+row],wide(ask.value).c_str());apply(true);require(doc.lines[size_t(record)].find("|"+std::string(ask.key)+"="+ask.value)!=std::string::npos,what+" was not kept: "+doc.lines[size_t(record)]);
      require(validateDocument(),"the engine refused "+what+": "+doc.lines[size_t(record)]);for(int i=0;i<4&&doc.text()!=was;++i)SendMessageW(window,WM_COMMAND,Undo,0);}
     report<<"PASS: throwing, dents, currents, ladders and shown cameras are offered in words, kept, and taken by the engine\n"<<std::flush;}
  }
