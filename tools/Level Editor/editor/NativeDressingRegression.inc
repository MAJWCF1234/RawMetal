  void verifyDressingRegressions() {
    auto require=[](bool okay,const char* message){if(!okay)throw std::runtime_error(std::string("Dressing regression: ")+message);};
    auto reset=[&]{doc.newCampaign("Dressing regression");doc.addRoom("Room");map=layer=0;record=-1;selectedRecords.clear();history.clear();future.clear();autoDressingEnabled=false;autoDetail=false;richDetail=false;smartSnap=false;objectDrag=brushing=scrubbing=false;refresh();};
    std::ofstream report(root/L"native-editor-dressing-regression-test.txt");
    reset();
    for(auto i:doc.records("LAYER",0)){auto f=NativeDocument::fields(doc.lines[i]);f[4]="5";doc.replace(i,f);}
    for(auto i:doc.records("MAP",0)){auto f=NativeDocument::fields(doc.lines[i]);f[7]="5";f[9]="9.5";doc.replace(i,f);}
    for(auto i:doc.records("LIGHT",0)){auto f=NativeDocument::fields(doc.lines[i]);f[4]="9.3";doc.replace(i,f);}
    doc.addOnLayer({"DOOR","0","6","8","7","0","0","0","0","0","-1"},0);
    creation::Box approach{7,8,.5f,.5f,5,6};
    require(!creationFits(approach),"Furniture can block a door approach when the base layer is elevated");
    eraseNativeObject(doc,doc.records("DOOR",0).front());
    require(creationFits(approach),"Door approach fixture is blocked for a reason unrelated to the door");
    report<<"PASS: elevated-base doors reserve their actual world-space approach clearance\n"<<std::flush;

    reset();paintNativeFloor(10.2f,10,10.4f,11,18);
    auto stripe=doc.lines[doc.records("STRUCT",0).front()];std::vector<int> cell{10*24+10};
    addCreationFloor(cell,15);
    require(std::find(doc.lines.begin(),doc.lines.end(),stripe)!=doc.lines.end(),"Automatic floor changed the authored stripe");
    float area=0;int generated=0;std::vector<creation::Box> patches;
    for(auto i:doc.records("STRUCT",0)){auto f=NativeDocument::fields(doc.lines[i]);if(!nativeFloorSlab(f))continue;
      area+=(number(f[4],0)-number(f[2],0))*(number(f[5],0)-number(f[3],0));generated+=doc.automatic(i,0);
      patches.push_back({(number(f[2],0)+number(f[4],0))*.5f,(number(f[3],0)+number(f[5],0))*.5f,number(f[4],0)-number(f[2],0),number(f[5],0)-number(f[3],0),number(f[6],0),number(f[7],0)});
    }
    require(std::abs(area-1)<.0005f&&generated==2,"A partial painted stripe prevented the rest of its floor cell from being dressed");
    for(size_t a=0;a<patches.size();++a)for(size_t b=a+1;b<patches.size();++b)require(!creation::overlaps(patches[a],patches[b]),"Automatic floor overlaps an existing authored patch");
    auto finished=doc.text();addCreationFloor(cell,15);require(doc.text()==finished,"Repeating floor creation duplicates partial-cell pieces");
    require(validateDocument(),"Engine rejected the painted and automatically filled floor");
    auto folder=root/L".build"/L"dressing";fs::create_directories(folder);path=folder/L"partial-floor.rmc";saveTo(path);NativeDocument reopened;reopened.open(path);require(reopened.text()==doc.text(),"Partial floor did not save/reopen exactly");
    report<<"PASS: exact partial-cell automatic floor coverage preserves authored stripes without overlaps, survives repeat and native save/reopen\n"<<std::flush;

    reset();createFloorLayer();float z=layerElevation();
    std::vector<std::string> visual{"STRUCT","0","10","10","12","12",nativeNumber(z-.25f),nativeNumber(z),"0","15","0"};
    doc.addOnLayer(visual,layer);auto visualLine=doc.lines[doc.records("STRUCT",0).back()];
    auto shaped=visual;shaped[10]="1";shaped.push_back("7");shaped.push_back("0");doc.addOnLayer(shaped,layer);auto shapedLine=doc.lines[doc.records("STRUCT",0).back()];
    require(!nativeFloorSlab(visual)&&!nativeFloorSlab(shaped),"A non-solid or shaped decoration is classified as a full rectangular floor");
    auto support=nativeWalkableCells();require(!support[10*24+10],"Decorative architecture falsely supplies full-cell upstairs support");
    paintNativeFloor(10,10,11,11,15);
    require(std::find(doc.lines.begin(),doc.lines.end(),visualLine)!=doc.lines.end()&&std::find(doc.lines.begin(),doc.lines.end(),shapedLine)!=doc.lines.end(),"Floor painting cuts unrelated decorative geometry");
    require(validateDocument(),"Engine rejected native architecture after floor painting");
    report<<"PASS: decorative/non-solid native structures are not full-cell floors and survive floor painting\n"<<std::flush;

    reset();autoDressingEnabled=true;richDetail=autoDetail=true;
    for(int y=0;y<24;++y)for(int x=0;x<24;++x)doc.paint(0,0,x,y,x>=4&&x<=14&&y>=4&&y<=12?'.':'#');
    lastRoomX=8;lastRoomY=8;
    auto roomCells=roomAt(8,8);
    int bench=retro::model::lab_clean_bench;const auto& benchDim=retro::model::size[bench];
    doc.add({"FIXTURE","0",std::to_string(bench),"8","6","0",nativeNumber(benchDim[0]),nativeNumber(benchDim[1]),nativeNumber(benchDim[2]),"0","1"});
    auto userBench=doc.lines[doc.records("FIXTURE",0).back()];
    require(dressingTheme(roomCells)==3,"User lab clean bench did not infer Lab & clinic theme");
    dressRoomCells(roomCells);
    bool labChair=false;
    for(auto i:doc.records("FIXTURE",0)){auto f=NativeDocument::fields(doc.lines[i]);
      if(int(number(f[2],-1))==retro::model::scrap_chair){
        require(std::abs(number(f[3],0)-8)<.35f&&number(f[4],0)>6&&number(f[4],0)<9&&std::cos(number(f[9],0))<-.9f,"Lab bench chair did not sit facing the clean bench");
        labChair=true;
      }
    }
    require(labChair,"Autodressing did not pair a chair with the lab clean bench");
    auto beforeShuffle=doc.text();
    shuffleRoomDressing();
    require(doc.text()!=beforeShuffle&&dressingSeedFor(roomCells)==1,"Shuffle room did not advance seed and re-layout automatic pieces");
    require(std::find(doc.lines.begin(),doc.lines.end(),userBench)!=doc.lines.end(),"Shuffle room altered a user-placed fixture");
    cycleRoomTheme();
    require(dressingStoredTheme(roomCells)==4,"Cycle room theme did not advance from Lab & clinic (3) to Locker bay (4)");
    require(std::find(doc.lines.begin(),doc.lines.end(),userBench)!=doc.lines.end(),"Cycle room theme altered a user-placed fixture");
    require(validateDocument(),"Engine rejected room after shuffle and theme cycle");
    report<<"PASS: lab clean bench anchor pairing, room shuffle seed, and theme cycling preserve user pieces and pass engine validation\n"<<std::flush;

    reset();autoDressingEnabled=true;richDetail=autoDetail=true;
    for(int y=0;y<24;++y)for(int x=0;x<24;++x)doc.paint(0,0,x,y,x>=3&&x<=16&&y>=3&&y<=13?'.':'#');
    lastRoomX=9;lastRoomY=8;
    auto bigCells=roomAt(9,8);
    dressRoomCells(bigCells,1);
    int loungeSofas=0,loungeArmchairs=0;
    for(auto i:doc.records("FIXTURE",0)){auto f=NativeDocument::fields(doc.lines[i]);
      int m=int(number(f[2],-1));
      if(m==retro::model::office_couch_green||m==retro::model::fur_sofa)++loungeSofas;
      if(m==retro::model::office_armchair_green||m==retro::model::fur_armchair)++loungeArmchairs;
    }
    require(loungeSofas==2&&loungeArmchairs==2,"Large lounge did not pair both sofas with their matching armchairs");
    clearAutomaticRoom(bigCells,"FIXTURE");
    dressRoomCells(bigCells,2);
    auto wallsNow=barriers();bool hasIsland=false;
    for(auto i:doc.records("FIXTURE",0)){auto f=NativeDocument::fields(doc.lines[i]);
      int m=int(number(f[2],-1));
      if(auto box=creationBox(f);box&&dressingIslandPiece(m)&&dressingIsIslandSpot(*box,wallsNow))hasIsland=true;
    }
    require(hasIsland,"Spacious storage room did not place any center-room island piece");
    size_t autoCountBeforePin=0;
    for(auto i:doc.records("FIXTURE",0))autoCountBeforePin+=doc.automatic(i,0);
    require(autoCountBeforePin>0,"Room had no automatic fixtures before pinning");
    pinRoomDressing();
    size_t autoCountAfterPin=0;
    for(auto i:doc.records("FIXTURE",0))autoCountAfterPin+=doc.automatic(i,0);
    require(autoCountAfterPin==0,"Pin room dressing left automatic fixtures unclaimed");
    std::vector<std::string> pinnedLines;
    for(auto i:doc.records("FIXTURE",0))pinnedLines.push_back(doc.lines[i]);
    shuffleRoomDressing();
    for(const auto& line:pinnedLines)
      require(std::find(doc.lines.begin(),doc.lines.end(),line)!=doc.lines.end(),"Shuffling after pinRoomDressing removed or altered a pinned fixture");
    require(validateDocument(),"Engine rejected spacious room after multi-sofa pairing, center islands, and pinning");
    report<<"PASS: multi-sofa lounge pairing, spacious center-room island placement, and pinRoomDressing preserve claimed decor and pass engine validation\n";
  }
