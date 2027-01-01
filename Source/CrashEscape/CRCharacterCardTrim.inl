struct FRosterSweep
{
    TConstArrayView<FVector2f> Outline;
    TConstArrayView<float> Distances;
    float Phase;
    float Opacity;

    float Offset(float Fraction) const
    {
        // Two opposite highlights share a clockwise phase along the rounded contour.
        return .5f*(FMath::Frac(2.f*(Fraction-Phase)+2.5f)-.5f);
    }

    float Intensity(float SignedOffset) const
    {
        const float Falloff=SignedOffset<0.f?.158f:.096f;
        return Opacity*(1.f-FMath::SmoothStep(.027f,Falloff,FMath::Abs(SignedOffset)));
    }

    float LightAt(FVector2f Point) const
    {
        if(Opacity<=0.f)return 0.f;

        // Inlaid details follow the same sweep as the nearest point of the outer contour.
        float Nearest=TNumericLimits<float>::Max();
        float Along=0.f;
        for(int32 Edge=0;Edge<Outline.Num();++Edge)
        {
            const FVector2f Start=Outline[Edge];
            const FVector2f Delta=Outline[(Edge+1)%Outline.Num()]-Start;
            const float LengthSquared=Delta.SizeSquared();
            if(LengthSquared<=0.f)continue;
            const float T=FMath::Clamp(FVector2f::DotProduct(Point-Start,Delta)/LengthSquared,0.f,1.f);
            const float Separation=(Point-Start-T*Delta).SizeSquared();
            if(Separation<Nearest)
            {
                Nearest=Separation;
                Along=FMath::Lerp(Distances[Edge],Distances[Edge+1],T);
            }
        }
        return Intensity(Offset(Along/Distances.Last()));
    }
};

enum class ETrimTone : uint8 { Metal, Color, Light, Accent, Inset };

struct FCardTrimPainter
{
    const FGeometry& Geometry;
    FSlateWindowElementList& Elements;
    int32 Layer;
    TConstArrayView<FVector2f> Corners;
    const CRCharacterThemes::FTheme& Theme;
    const FRosterSweep& Sweep;

    void Plate(std::initializer_list<FVector2f> Points,ETrimTone Tone,float Emission=.55f) const
    {
        TArray<FVector2f,TInlineAllocator<8>> Positions;
        for(const FVector2f UV:Points)Positions.Add(Project(UV));
        const FLinearColor Base=PlateColor(Tone);
        PaintFace(Positions,Base,Emission);

        TArray<FVector2f> Border(Positions.GetData(),Positions.Num());
        Border.Add(Positions[0]);
        TArray<FLinearColor> Colors;
        Colors.Reserve(Border.Num());
        for(const FVector2f Point:Border)
        {
            const float Level=Sweep.LightAt(Point)*Emission;
            const FLinearColor Edge=Tone==ETrimTone::Inset?Base*.58f:FMath::Lerp(Base,Theme.Accent,.27f);
            Colors.Add(FMath::Lerp(Edge,Theme.Frame,Level));
        }
        FSlateDrawElement::MakeLines(Elements,Layer+1,Geometry.ToPaintGeometry(),MoveTemp(Border),MoveTemp(Colors),
            ESlateDrawEffect::None,FLinearColor::White,true,1.15f);
    }

    void Rail(std::initializer_list<FVector2f> Points,float Thickness=1.8f,float Emission=1.f) const
    {
        TArray<FVector2f> Line;
        Line.Add(Project(*Points.begin()));
        for(auto Point=Points.begin()+1;Point!=Points.end();++Point)
        {
            const FVector2f A=Line.Last(),B=Project(*Point);
            const int32 Steps=Sweep.Opacity>0.f?FMath::Max(1,FMath::CeilToInt((B-A).Size()/5.f)):1;
            for(int32 Step=1;Step<=Steps;++Step)Line.Add(FMath::Lerp(A,B,float(Step)/Steps));
        }

        TArray<FLinearColor> Core,Glow;
        Core.Reserve(Line.Num());
        Glow.Reserve(Line.Num());
        const auto Standby=FMath::Lerp(Theme.Mid,Theme.Frame,.72f);
        const auto Lit=FMath::Lerp(Theme.Frame,FLinearColor::White,.38f);
        for(const FVector2f Point:Line)
        {
            const float Light=Sweep.LightAt(Point)*Emission;
            Core.Add(FMath::Lerp(Standby,Lit,Light));
            Glow.Add(Theme.Frame.CopyWithNewOpacity(Light*.49f));
        }
        if(Sweep.Opacity>0.f&&Emission>0.f)
            FSlateDrawElement::MakeLines(Elements,Layer+2,Geometry.ToPaintGeometry(),Line,MoveTemp(Glow),
                ESlateDrawEffect::None,FLinearColor::White,true,Thickness+4.f);
        FSlateDrawElement::MakeLines(Elements,Layer+3,Geometry.ToPaintGeometry(),MoveTemp(Line),MoveTemp(Core),
            ESlateDrawEffect::None,FLinearColor::White,true,Thickness);
    }

    void Rivet(FVector2f UV,float Radius=3.f) const
    {
        const FVector2f Center=Project(UV);
        TArray<FVector2f,TInlineAllocator<8>> Ring;
        for(int32 Index=0;Index<8;++Index)
        {
            const float Angle=(2.f*PI*Index)/8;
            Ring.Add(Center+Radius*FVector2f(FMath::Cos(Angle),FMath::Sin(Angle)));
        }
        PaintFace(Ring,FMath::Lerp(Theme.Mid,FLinearColor::White,.16f),.26f);
        const TArray<FVector2f> Groove={Center+FVector2f(-Radius*.43f,Radius*.22f),Center+FVector2f(Radius*.43f,-Radius*.22f)};
        FSlateDrawElement::MakeLines(Elements,Layer+2,Geometry.ToPaintGeometry(),Groove,
            ESlateDrawEffect::None,Theme.Dark,true,1.3f);
    }

private:
    FVector2f Project(FVector2f UV) const
    {
        const FVector2f Top=FMath::Lerp(Corners[0],Corners[1],UV.X);
        const FVector2f Bottom=FMath::Lerp(Corners.Last(),Corners[Corners.Num()-2],UV.X);
        return FMath::Lerp(Top,Bottom,UV.Y);
    }

    FLinearColor PlateColor(ETrimTone Tone) const
    {
        switch(Tone)
        {
        case ETrimTone::Metal:return FMath::Lerp(Theme.Dark,Theme.Mid,.76f);
        case ETrimTone::Color:return FMath::Lerp(Theme.Mid,Theme.Frame,.55f);
        case ETrimTone::Light:return FMath::Lerp(Theme.Frame,Theme.Accent,.24f);
        case ETrimTone::Accent:return Theme.Accent;
        case ETrimTone::Inset:return (Theme.Dark*.21f).CopyWithNewOpacity(1.f);
        }
        return Theme.Dark;
    }

    void PaintFace(TConstArrayView<FVector2f> Points,FLinearColor Base,float Emission) const
    {
        float MinY=Points[0].Y,MaxY=MinY;
        for(const FVector2f Point:Points)
        {
            MinY=FMath::Min(MinY,Point.Y);
            MaxY=FMath::Max(MaxY,Point.Y);
        }
        const auto Crest=FMath::Lerp(Theme.Frame,FLinearColor::White,.2f);
        TArray<FSlateVertex> Vertices;
        Vertices.Reserve(Points.Num());
        TArray<SlateIndex> Triangles;
        Triangles.Reserve((Points.Num()-2)*3);
        for(int32 Index=0;Index<Points.Num();++Index)
        {
            const FVector2f Point=Points[Index];
            const float Shade=FMath::Lerp(1.17f,.55f,(Point.Y-MinY)/FMath::Max(MaxY-MinY,1.f));
            const auto Color=FMath::Lerp(Base*Shade,Crest,Sweep.LightAt(Point)*Emission).CopyWithNewOpacity(1.f);
            Vertices.Add(ColorVertex(Geometry,Point,Color));
            if(Index>=2)Triangles.Append({0,SlateIndex(Index-1),SlateIndex(Index)});
        }
        FSlateDrawElement::MakeCustomVerts(Elements,Layer,WhiteResource(),Vertices,Triangles,nullptr,0,0);
    }
};

inline void PaintCardTrim(const FCardTrimPainter& Painter,int32 Portrait)
{
    switch(Portrait)
    {
    case 0: // Pilot: two tapered airspeed vanes.
        Painter.Plate({{.05f,.930f},{.970f,.884f},{.945f,.973f},{.038f,.973f}},ETrimTone::Metal,.16f);
        Painter.Plate({{.33f,.936f},{.963f,.892f},{.925f,.917f}},ETrimTone::Light,.95f);
        Painter.Plate({{.50f,.961f},{.950f,.927f},{.906f,.955f}},ETrimTone::Color,.84f);
        Painter.Rail({{.10f,.925f},{.963f,.883f}},1.4f,.70f);
        break;
    case 1: // Chef: brushed copper and three grille slots.
        Painter.Plate({{.038f,.888f},{.969f,.888f},{.949f,.963f},{.039f,.968f}},ETrimTone::Metal,.65f);
        Painter.Rail({{.045f,.888f},{.965f,.888f}},1.6f,.82f);
        for(int32 Slot=0;Slot<3;++Slot)
        {
            const float U=.63f+.091f*Slot;
            Painter.Plate({{U+.068f,.902f},{U+.097f,.902f},{U+.034f,.953f},{U+.006f,.953f}},ETrimTone::Inset,0.f);
            Painter.Rail({{U+.004f,.952f},{U+.065f,.902f}},1.15f,.68f);
        }
        break;
    case 2: // Driver: warning stripes cut into amber rails.
        Painter.Plate({{.052f,.028f},{.944f,.028f},{.969f,.070f},{.046f,.070f}},ETrimTone::Color,.62f);
        Painter.Plate({{.039f,.922f},{.154f,.892f},{.966f,.892f},{.939f,.970f},{.038f,.970f}},ETrimTone::Color,.76f);
        for(int32 Slot=0;Slot<4;++Slot)
        {
            const float Top=.15f+.174f*Slot;
            const float Bottom=.50f+.099f*Slot;
            Painter.Plate({{Top+.043f,.029f},{Top+.104f,.029f},{Top+.059f,.056f},{Top,.056f}},ETrimTone::Inset,0.f);
            Painter.Plate({{Bottom+.067f,.908f},{Bottom+.112f,.908f},{Bottom+.046f,.956f},{Bottom,.956f}},ETrimTone::Inset,0.f);
        }
        Painter.Rail({{.043f,.920f},{.154f,.891f},{.963f,.891f}},1.5f,.88f);
        break;
    case 3: // Mechanic: stepped flange and a fastener.
        Painter.Plate({{.037f,.909f},{.689f,.909f},{.689f,.964f},{.037f,.964f}},ETrimTone::Metal,.45f);
        Painter.Plate({{.652f,.909f},{.757f,.843f},{.794f,.882f},{.697f,.964f}},ETrimTone::Metal,.58f);
        Painter.Plate({{.757f,.843f},{.969f,.843f},{.951f,.896f},{.759f,.896f}},ETrimTone::Color,.62f);
        Painter.Plate({{.818f,.909f},{.953f,.893f},{.934f,.966f},{.749f,.966f}},ETrimTone::Light,.20f);
        Painter.Rail({{.047f,.908f},{.655f,.908f},{.758f,.843f},{.963f,.843f}},1.6f,.84f);
        Painter.Rivet({.875f,.933f},3.4f);
        break;
    case 4: // Aviator: wrapped canopy rail and a three-feather wing.
        Painter.Plate({{.035f,.172f},{.068f,.093f},{.082f,.126f}}, ETrimTone::Color);
        Painter.Plate({{.068f,.093f},{.153f,.035f},{.145f,.066f},{.082f,.126f}}, ETrimTone::Color);
        Painter.Plate({{.153f,.035f},{.238f,.035f},{.145f,.066f}}, ETrimTone::Color);
        Painter.Plate({{.151f,.036f},{.975f,.036f},{.975f,.063f},{.142f,.066f}}, ETrimTone::Metal);
        Painter.Rail({{.041f,.215f},{.080f,.136f},{.144f,.083f},{.230f,.066f},{.975f,.066f}}, 2.3f);
        Painter.Plate({{.047f,.934f},{.685f,.934f},{.661f,.972f},{.047f,.972f}}, ETrimTone::Color);
        Painter.Plate({{.651f,.968f},{.782f,.874f},{.777f,.913f},{.692f,.968f}}, ETrimTone::Light, .72f);
        Painter.Plate({{.782f,.874f},{.961f,.844f},{.924f,.893f},{.777f,.913f}}, ETrimTone::Light, .72f);
        Painter.Plate({{.703f,.968f},{.776f,.922f},{.770f,.949f},{.745f,.968f}}, ETrimTone::Light, .72f);
        Painter.Plate({{.776f,.922f},{.922f,.905f},{.882f,.937f},{.770f,.949f}}, ETrimTone::Light, .72f);
        Painter.Plate({{.785f,.969f},{.884f,.948f},{.864f,.970f}}, ETrimTone::Light, .55f);
        break;
    case 5: // Punk: two opposite jagged cuts through the rail.
        Painter.Plate({{.112f,.040f},{.666f,.040f},{.631f,.070f},{.090f,.070f}}, ETrimTone::Color);
        Painter.Plate({{.361f,.933f},{.895f,.933f},{.920f,.970f},{.319f,.970f}}, ETrimTone::Color);
        Painter.Rail({{.038f,.119f},{.109f,.054f},{.633f,.054f}}, 2.8f);
        Painter.Rail({{.340f,.950f},{.894f,.950f},{.964f,.875f}}, 2.8f);
        Painter.Rail({{.768f,.037f},{.672f,.088f},{.878f,.055f},{.790f,.126f},{.970f,.091f}}, 3.6f);
        Painter.Rail({{.036f,.929f},{.231f,.868f},{.142f,.928f},{.313f,.893f},{.222f,.968f}}, 3.6f);
        break;
    case 6: // Racer: metal corner rails and two checkered patches.
        Painter.Plate({{.112f,.037f},{.717f,.037f},{.683f,.071f},{.077f,.071f}}, ETrimTone::Metal);
        Painter.Plate({{.316f,.928f},{.898f,.928f},{.895f,.969f},{.276f,.969f}}, ETrimTone::Metal);
        Painter.Plate({{.898f,.928f},{.956f,.881f},{.956f,.919f},{.895f,.969f}}, ETrimTone::Metal);
        Painter.Rail({{.037f,.128f},{.108f,.055f},{.677f,.055f}}, 2.0f, .85f);
        Painter.Rail({{.313f,.947f},{.894f,.947f},{.964f,.885f}}, 2.0f, .85f);
        for(int32 Row=0;Row<2;++Row)
            for(int32 Column=0;Column<4;++Column)
            {
                const float X=Column*.060f;
                const float Y=Row*.037f;
                const ETrimTone Tone=(Row+Column)%2?ETrimTone::Inset:ETrimTone::Light;
                Painter.Plate({{.723f+X,.042f+Y},{.776f+X,.042f+Y},{.776f+X,.078f+Y},{.723f+X,.078f+Y}}, Tone, .65f);
                Painter.Plate({{.048f+X,.892f+Y},{.101f+X,.892f+Y},{.101f+X,.928f+Y},{.048f+X,.928f+Y}}, Tone, .65f);
            }
        break;
    case 7: // Tourist: dashed map route and markers at opposite corners.
        Painter.Plate({{.100f,.039f},{.783f,.039f},{.755f,.070f},{.077f,.070f}}, ETrimTone::Color, .35f);
        Painter.Plate({{.205f,.933f},{.905f,.933f},{.931f,.962f},{.190f,.962f}}, ETrimTone::Color, .35f);
        for(int32 Dash=0;Dash<4;++Dash)
        {
            const float Offset=Dash*.061f;
            Painter.Rail({{.570f+Offset,.081f},{.608f+Offset,.081f}}, 1.9f, .85f);
            Painter.Rail({{.130f+Offset,.922f},{.168f+Offset,.922f}}, 1.9f, .85f);
        }
        for(int32 Dash=0;Dash<3;++Dash)
        {
            const float Offset=Dash*.063f;
            Painter.Rail({{.966f,.155f+Offset},{.966f,.191f+Offset}}, 1.8f, .85f);
            Painter.Rail({{.039f,.718f+Offset},{.039f,.754f+Offset}}, 1.8f, .85f);
        }
        Painter.Rivet({.874f,.080f}, 5.3f);
        Painter.Rivet({.088f,.924f}, 5.3f);
        break;
    case 8: // Welder: three warm gouges at each end of the metal rail.
        Painter.Plate({{.113f,.036f},{.778f,.036f},{.749f,.061f},{.092f,.061f}}, ETrimTone::Metal, .25f);
        Painter.Plate({{.278f,.943f},{.900f,.943f},{.919f,.969f},{.246f,.969f}}, ETrimTone::Metal, .25f);
        Painter.Plate({{.966f,.110f},{.966f,.942f},{.939f,.970f},{.939f,.151f}}, ETrimTone::Metal, .25f);
        Painter.Plate({{.786f,.094f},{.820f,.037f},{.850f,.037f}}, ETrimTone::Color, .85f);
        Painter.Plate({{.830f,.116f},{.891f,.037f},{.930f,.037f}}, ETrimTone::Light, .85f);
        Painter.Plate({{.878f,.128f},{.973f,.061f},{.969f,.095f}}, ETrimTone::Color, .85f);
        Painter.Plate({{.036f,.912f},{.036f,.880f},{.130f,.843f}}, ETrimTone::Color, .85f);
        Painter.Plate({{.043f,.969f},{.165f,.868f},{.098f,.969f}}, ETrimTone::Light, .85f);
        Painter.Plate({{.137f,.969f},{.218f,.893f},{.185f,.969f}}, ETrimTone::Color, .85f);
        break;
    case 9: // Storm: lightning cuts down the slanted right rail.
        Painter.Plate({{.07f,.044f},{.535f,.044f},{.483f,.085f},{.050f,.085f}},ETrimTone::Color,.58f);
        Painter.Plate({{.154f,.908f},{.605f,.908f},{.561f,.967f},{.101f,.967f}},ETrimTone::Metal,.51f);
        Painter.Plate({{.957f,.835f},{.959f,.953f},{.910f,.971f},{.55f,.971f}},ETrimTone::Color,.72f);
        Painter.Rail({{.590f,.951f},{.884f,.951f},{.953f,.872f},{.968f,.471f},
            {.862f,.568f},{.939f,.417f},{.965f,.198f}},3.2f,1.f);
        break;
    case 10: // Spectre: two split translucent panels with a raised lower edge.
        Painter.Plate({{.051f,.047f},{.625f,.047f},{.577f,.083f},{.041f,.083f}},ETrimTone::Metal,.36f);
        Painter.Plate({{.045f,.909f},{.966f,.909f},{.943f,.974f},{.04f,.974f}},ETrimTone::Metal,.40f);
        Painter.Plate({{.496f,.962f},{.686f,.839f},{.831f,.839f},{.659f,.962f}},ETrimTone::Color,.92f);
        Painter.Plate({{.715f,.962f},{.846f,.880f},{.958f,.880f},{.833f,.962f}},ETrimTone::Light,.70f);
        Painter.Rail({{.499f,.962f},{.686f,.839f},{.828f,.839f}},1.9f,.98f);
        Painter.Rail({{.716f,.961f},{.846f,.881f},{.956f,.881f}},1.9f,.88f);
        break;
    case IskraPortraitIndex: // Iskra: a single enamel corner with the suit's offset red insert.
        Painter.Plate({{.052f,.039f},{.369f,.039f},{.331f,.075f},{.043f,.075f}},ETrimTone::Metal,.38f);
        Painter.Plate({{.048f,.932f},{.712f,.932f},{.678f,.970f},{.046f,.970f}},ETrimTone::Metal,.48f);
        Painter.Plate({{.616f,.970f},{.786f,.880f},{.956f,.880f},{.926f,.970f}},ETrimTone::Accent,.68f);
        Painter.Plate({{.751f,.963f},{.841f,.912f},{.947f,.912f},{.930f,.963f}},ETrimTone::Light,.94f);
        break;
    case 12: // Nox: two facets of a violet inlay join at the lower bevel.
        Painter.Plate({{.040f,.247f},{.040f,.096f},{.092f,.080f},{.081f,.163f}},ETrimTone::Color,.48f);
        Painter.Plate({{.042f,.098f},{.126f,.042f},{.202f,.042f},{.102f,.098f}},ETrimTone::Color,.48f);
        Painter.Plate({{.240f,.044f},{.961f,.044f},{.960f,.068f},{.206f,.068f}},ETrimTone::Metal,.34f);
        Painter.Plate({{.050f,.912f},{.696f,.912f},{.625f,.970f},{.038f,.970f}},ETrimTone::Metal,.50f);
        Painter.Plate({{.752f,.969f},{.832f,.844f},{.975f,.769f},{.954f,.901f},{.850f,.969f}},ETrimTone::Color,.72f);
        Painter.Plate({{.778f,.960f},{.846f,.877f},{.950f,.813f},{.914f,.902f}},ETrimTone::Light,.80f);
        Painter.Plate({{.846f,.877f},{.955f,.806f},{.914f,.902f}},ETrimTone::Accent,.76f);
        Painter.Rail({{.629f,.964f},{.756f,.914f},{.832f,.844f},{.965f,.772f}},2.2f,.93f);
        break;
    case 13: // Mirage: two crimson slashes nested into the corner.
        Painter.Plate({{.055f,.923f},{.851f,.923f},{.806f,.960f},{.055f,.960f}},ETrimTone::Metal,.46f);
        Painter.Plate({{.804f,.903f},{.862f,.903f},{.809f,.967f},{.750f,.967f}},ETrimTone::Color,.76f);
        Painter.Plate({{.899f,.896f},{.957f,.896f},{.900f,.959f},{.844f,.963f}},ETrimTone::Light,.80f);
        Painter.Rail({{.058f,.923f},{.725f,.923f}},1.4f,.64f);
        break;
    default:break;
    }
}
