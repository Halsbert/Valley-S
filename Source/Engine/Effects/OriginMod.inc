// Part of Origin. Parameter IDs remain stable when changing the editor layout.
static void expand (std::vector<ParamSpec>& s)
{
    auto add=[&](ParamSpec spec,int number)
    {
        const auto suffix=std::to_string(number+1);
        spec.id+=suffix.c_str();
        spec.name+=" ";
        spec.name+=suffix.c_str();
        s.push_back(std::move(spec));
    };
    s.push_back(choice("keyboardMode","Modo",{"Poly","Mono","Legato"},0));
    s.push_back(p("glideMs","Glide",0,2000,0,Unit::ms,100));
    s.push_back(p("analogue","Analog",0,100,0,Unit::percent));
    s.push_back(p("feedbackAmt","Feedback",0,85,0,Unit::percent));
    s.push_back(p("phaseSpread","Fase libre",0,100,0,Unit::percent));
    s.push_back(p("stereoBody","Ancho",0,150,100,Unit::percent));
    for(int i=0;i<3;++i)
    {
        add(choice("stackSize","Voces",{"1","2","3","4","5","6","7","8","9","10","11","12","13","14","15","16"},0),i);
        add(p("spreadCt","Detune",0,90,13,Unit::plain),i);
        add(p("stackWidth","Estereo",0,100,60,Unit::percent),i);
        add(choice("warpType","Warp",{"Off","Bend","Sync","Mirror","Asym","Fold","AM","PM"},0),i);
        add(p("warpDepth","Cantidad",0,100,30,Unit::percent),i);
        add(choice("warpInput","Entrada",{"A","B","C","Sub"},2),i);
    }
    for(int i=0;i<8;++i) add(p("macro","Macro",0,100,0,Unit::percent),i);
    for(int i=0;i<4;++i)
    {
        add(p("auxAttack","Ataque",1,5000,50,Unit::ms,200),i);
        add(p("auxDecay","Caida",1,5000,600,Unit::ms,300),i);
        add(p("auxSustain","Sosten",0,100,35,Unit::percent),i);
        add(p("auxRelease","Salida",5,6000,450,Unit::ms,500),i);
    }
    for(int i=0;i<8;++i)
    {
        add(choice("modShape","Onda",{"Seno","Triangulo","Rampa","Pulso","Aleatorio","Dibujo","Envolvente"},0),i);
        add(p("modPeriod","Ciclo",.0625f,16,1,Unit::plain,1),i);
        add(choice("modClock","Reloj",{"Beats","Hz"},0),i);
        add(p("modOffset","Fase",0,100,0,Unit::percent),i);
    }
    for(int i=0;i<origin::slotCount;++i)
    {
        add(choice("routeIn","Fuente",{"Off","LFO 1","LFO 2","LFO 3","LFO 4","LFO 5","LFO 6","LFO 7","LFO 8",
            "ENV 1","ENV 2","ENV 3","ENV 4","Macro 1","Macro 2","Macro 3","Macro 4","Macro 5","Macro 6","Macro 7","Macro 8",
            "Velocidad","Nota","Presion","CC74","Rueda","Seguidor","Azar","Amp ENV","Org X","Org Y","Org Z"},0),i);
        add(choice("routeOut","Destino",{"Corte","Resonancia","Vocal","FM","Forma A","Forma B","Forma C",
            "Nivel A","Nivel B","Nivel C","Pan","Pitch","Drive","Filtro B","Warp A","Warp B","Warp C",
            "Ciclo LFO 1","Ciclo LFO 2","Ciclo LFO 3","Ciclo LFO 4","Ciclo LFO 5","Ciclo LFO 6","Ciclo LFO 7","Ciclo LFO 8","Materia","Contacto","Dureza","Indice FM","Reactor","Empuje","Pliegue"},0),i);
        add(p("routeDepth","Profundidad",-100,100,0,Unit::percent),i);
    }
    s.push_back(p("tape","Cinta",0,100,0,Unit::percent));
    s.push_back(p("chorus","Chorus",0,100,0,Unit::percent));
    s.push_back(p("echoMix","Delay",0,100,0,Unit::percent));
    s.push_back(p("echoBeat","Beats",.125f,2,.75f,Unit::plain));
    s.push_back(p("echoFeed","Retorno",0,90,33,Unit::percent));
    s.push_back(p("echoDamp","Oscuro",0,95,50,Unit::percent));
    s.push_back(p("ring","Anillo",0,100,0,Unit::percent));
    s.push_back(p("ringHz","Hz anillo",1,1600,55,Unit::hz,120));
    s.push_back(p("comb","Comb",0,100,0,Unit::percent));
    s.push_back(p("combHz","Hz comb",42,1500,180,Unit::hz,220));
    s.push_back(p("crush","Bits mix",0,100,0,Unit::percent));
    s.push_back(p("resolution","Bits",3,16,10,Unit::bits));
    s.push_back(p("phaser","Phaser",0,100,0,Unit::percent));
    s.push_back(p("motionRate","Hz FX",.05f,10,.4f,Unit::hz,1));
    s.push_back(choice("order","Orden",{"Color > Tiempo > Fase","Tiempo > Fase > Color","Fase > Color > Tiempo","Color > Fase > Tiempo","Tiempo > Color > Fase","Fase > Tiempo > Color"},0));
    s.push_back(p("fxWet","Mezcla FX",0,100,100,Unit::percent));
    for(int i=0;i<128;++i)
        add(p("curveNode","Nodo",-100,100,float(100*std::sin(twoPi*(i%16)/16)),Unit::percent),i);
    s.push_back(choice("arpMode","Arpegio",{"Off","Arriba","Abajo","Alterno","Azar"},0));
    s.push_back(choice("arpDivision","Division",{"1/4","1/8","1/8T","1/16","1/32"},1));
    s.push_back(p("arpGate","Puerta",5,99,70,Unit::percent));
    s.push_back(choice("arpRange","Octavas",{"1","2","3","4"},0));
    s.push_back(p("shuffle","Swing",0,65,0,Unit::percent));
    s.push_back(p("accent","Acento",0,100,16,Unit::percent));
    s.push_back(choice("arpSteps","Longitud",{"1","2","3","4","5","6","7","8","9","10","11","12","13","14","15","16"},15));
    s.push_back(choice("stepPattern","Patron",{"Todos","Tresillo","Rotura","Contratiempo"},0));
    s.push_back(p("voiceWidth","Dispersion ct",0,25,0,Unit::plain));
    s.push_back(p("toneAge","Oscuridad",0,100,0,Unit::percent));
    s.push_back(choice("filterModel","Modelo",{"SVF","Cascada","Suave"},0));
    s.push_back(choice("satQuality","Saturacion",{"1x","2x","4x"},0));
    for(int i=0;i<128;++i) add(p("keyTune","Cents",-9600,9600,0,Unit::plain),i);
    for(int frame=0;frame<2;++frame)
        for(int i=0;i<origin::harmonics;++i)
        {
            const float gain=frame==0 ? (i%2==0?92.f/(i+1):0.f) : 85.f/(i+1);
            add(p(frame==0?"spectralA":"spectralB",frame==0?"Parcial A":"Parcial B",
                  0,100,gain,Unit::percent),i);
        }
    s.push_back(p("matterMix","Materia",0,100,0,Unit::percent));
    s.push_back(choice("matterType","Material",{"Cuerda","Lamina","Membrana","Aleacion"},0));
    s.push_back(p("matterTime","Cola T60",60,12000,2700,Unit::ms,1600));
    s.push_back(p("matterLoss","Amortiguar",0,100,38,Unit::percent));
    s.push_back(p("matterPoint","Contacto",0,100,27,Unit::percent));
    s.push_back(p("matterHard","Dureza",0,100,48,Unit::percent));
    s.push_back(p("matterStrike","Golpe",0,100,76,Unit::percent));
    s.push_back(p("matterRub","Friccion",0,100,0,Unit::percent));
    s.push_back(p("matterFeed","De OSC",0,100,0,Unit::percent));
    s.push_back(p("matterTune","Afinar",-24,24,0,Unit::plain));
    s.push_back(p("matterStiff","Rigidez",0,100,5,Unit::percent));
    s.push_back(p("matterDrop","Caida st",0,36,0,Unit::plain));
    s.push_back(p("orgAmount","Organism",0,100,0,Unit::percent));
    s.push_back(p("orgRate","Velocidad",.05f,8,1,Unit::plain,1));
    s.push_back(p("orgChaos","Caos",0,100,36,Unit::percent));
    s.push_back(p("orgMass","Inercia",80,3000,630,Unit::ms,500));
    s.push_back(p("orgBounce","Rebote",0,100,33,Unit::percent));
    s.push_back(p("orgLink","Vinculo",0,100,65,Unit::percent));
    s.push_back(p("orgCents","Deriva ct",0,50,5,Unit::plain));
    s.push_back(p("orgTone","Al corte",-100,100,35,Unit::percent));
    s.push_back(p("rxMix","Reactor",0,100,0,Unit::percent));
    s.push_back(p("rxIndex","Indice FM",0,100,38,Unit::percent));
    s.push_back(p("rxFeedback","Retorno",0,100,25,Unit::percent));
    s.push_back(p("rxDrive","Empuje",0,100,12,Unit::percent));
    s.push_back(p("rxFold","Pliegue",0,100,0,Unit::percent));
    s.push_back(choice("rxMode","Motor",{"Fase","FM","Mixto"},0));
    for(int i=0;i<8;++i)
    {
        add(p("rxRatio","Ratio",.125f,16,float(i+1),Unit::plain,2),i);
        add(p("rxFine","Cents",-100,100,0,Unit::plain),i);
        add(p("rxDepth","Nivel",0,100,i<2?85:55,Unit::percent),i);
        add(p("rxOut","Salida",0,100,i==0?90:0,Unit::percent),i);
        add(p("rxAttack","Ataque",0,3000,0,Unit::ms,120),i);
        add(p("rxDecay","Caida",0,8000,0,Unit::ms,650),i);
    }
    for(int i=0;i<64;++i)
        add(p("rxLink","Enlace",-100,100,i==1?35:0,Unit::percent),i);

    s.push_back(p("bodyLowHz","Cruce grave",55,320,125,Unit::hz,125));
    s.push_back(p("bodySub","Sub limpio",-24,6,0,Unit::dB));
    s.push_back(p("bodyBass","Graves",-12,6,0,Unit::dB));
    s.push_back(p("bodyDrive","Empuje",0,100,32,Unit::percent));
    s.push_back(p("bodyBias","Asimetría",0,100,22,Unit::percent));
    s.push_back(p("bodyFold","Pliegue",0,100,0,Unit::percent));
    s.push_back(p("bodyHighHz","Cruce alto",700,12000,3200,Unit::hz,3200));
    s.push_back(p("bodyAir","Saturación",0,100,8,Unit::percent));
    s.push_back(p("bodyTreble","Agudos",-24,6,0,Unit::dB));
    s.push_back(p("bodyMix","Mezcla",0,100,0,Unit::percent));
    s.push_back(choice("bodySolo","Escucha",{"Todo","Graves","Medios","Agudos","Sub limpio"},0));
    s.push_back(p("bodyTrim","Salida",-18,6,0,Unit::dB));
}

void modulate (Voice& v,const Channel& c,const float* a,double bpm)
{
    auto& m=v.motion;
    m.used=true;
    if (m.clock==0)
    {
        float source[32] {};
        for(int i=0;i<8;++i)
        {
            const float* cfg=a+origin::lfos+i*4;
            const double speed=(cfg[2]>.5f?cfg[1]:bpm/(60*cfg[1]))*std::exp2(3*m.depth[17+i]);
            m.phase[i]+=16*speed/rate;
            if(m.phase[i]>=1) { m.phase[i]-=1;m.random[i]=m.nextRandom(); }
            const bool once=int(cfg[0])==6;
            double t=m.phase[i]+cfg[3]*.01;
            t-=std::floor(t);
            if(once) t=std::min(1.,v.age*speed+cfg[3]*.01);
            display.modPosition[i].store(float(t),std::memory_order_relaxed);
            float out=0;
            switch(int(cfg[0]))
            {
                case 0: out=float(std::sin(twoPi*t)); break;
                case 1: out=float(1-4*std::abs(t-.5)); break;
                case 2: out=float(t*2-1); break;
                case 3: out=t<.5?1.f:-1.f; break;
                case 4: out=m.random[i]; break;
                default:{
                    const auto* curve=a+origin::curves+16*i;
                    const double u=(once?15:16)*t;
                    int k=std::min(15,int(u));
                    out=.01f*(curve[k]+float(u-k)*(curve[(k+1)%16]-curve[k]));
                }
            }
            source[1+i]=out;
            source[13+i]=a[origin::macros+i]*.01f;
        }
        for(int i=0;i<4;++i)
        {
            const float* e=a+origin::envelopes+4*i;
            if(v.released) m.env[i]*=float(std::exp(-16*6900/(rate*e[3])));
            else if(v.age*1000<e[0]) m.env[i]=float(v.age*1000/e[0]);
            else m.env[i]=float(e[2]*.01+(1-e[2]*.01)*std::exp(-4*(v.age*1000-e[0])/e[1]));
            source[9+i]=m.env[i];
        }
        source[21]=v.velocity;source[22]=(v.note-60)/60.f;
        source[23]=c.pressure;source[24]=c.slide;source[25]=c.wheel;
        source[26]=m.envelope;source[27]=m.voiceRandom;source[28]=v.amp;
        for(int i=0;i<3;++i) source[29+i]=v.orgOutput[i];
        std::fill_n(m.target,origin::destinations,0.f);
        for(int i=0;i<origin::slotCount;++i)
        {
            auto* slot=a+origin::routes+3*i;
            m.target[int(slot[1])]+=source[int(slot[0])]*slot[2]*.01f;
        }
        for(auto& d:m.target) d=std::clamp(d,-1.f,1.f);
    }
    m.clock=(m.clock+1)%16;
    for(int i=0;i<origin::destinations;++i) m.depth[i]+=.16f*(m.target[i]-m.depth[i]);
}
