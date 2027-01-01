#pragma once
#include "CoreMinimal.h"
// Shared material catalogue. Ownership is handled by CRFoundryProgress.
namespace CRVehicleStyles
{
 constexpr int32 Count=7;
 constexpr int32 CountFor(int32 Kind){return Kind==16?10:(Kind==17||Kind==18||Kind==19||Kind==20||Kind==21||Kind==22||Kind==23||Kind==24||Kind==25)?9:Count;}
 inline bool IsValid(int32 Kind,int32 ID){return ID>=0&&ID<CountFor(Kind);}
 inline bool IsValid(int32 ID){return ID>=0&&ID<Count;}
 inline bool IsUnlocked(int32 ID){return ID==0;}
 struct FStyle{const TCHAR* Name;const TCHAR* Detail;FColor Paint;FColor Accent;FColor Trim=FColor::White;FColor Rim=FColor::White;};
 inline const FStyle& Muscle(int32 ID)
 {
  static const FStyle Styles[]={
   {TEXT("Базовый"),TEXT("Фирменная фиолетовая окраска с лаймовыми акцентами."),FColor(144,35,220),FColor(177,235,28)},
   {TEXT("Ралли"),TEXT("Красная эмаль, светлые полосы и клетчатый рисунок."),FColor(205,37,40),FColor(242,222,180)},
   {TEXT("Хищник"),TEXT("Оранжевый кузов с тёмными следами когтей."),FColor(226,102,23),FColor(26,28,31)},
   {TEXT("Вольт"),TEXT("Графитовый кузов и бирюзовые разряды."),FColor(35,43,52),FColor(17,210,223)},
   {TEXT("Граффити"),TEXT("Светлая основа, фиолетовые и бирюзовые штрихи."),FColor(230,221,204),FColor(145,47,204)},
   {TEXT("Ноктюрн"),TEXT("Глубокий бордовый цвет с тонкими золотистыми линиями."),FColor(76,16,35),FColor(204,170,112)},
   {TEXT("Орбита"),TEXT("Тёмно-синий кузов с рисунком созвездий."),FColor(21,29,68),FColor(161,170,195)}
  };return Styles[IsValid(ID)?ID:0];
 }

 inline const TCHAR* Family(int32 Kind){switch(Kind){case 25:return TEXT("Baklan");case 24:return TEXT("Poloz");case 23:return TEXT("Tesak");case 18:return TEXT("Klyk");case 22:return TEXT("Forsazh");case 21:return TEXT("Virazh");case 20:return TEXT("Kometa");case 19:return TEXT("Bizon");case 17:return TEXT("Ricochet");case 16:return TEXT("Hornet");case 15:return TEXT("Vector");case 14:return TEXT("Barracuda");case 13:return TEXT("MuscleCar");case 1:return TEXT("RocketVan");case 12:return TEXT("ArmoredBuggy");case 11:return TEXT("KlinRaceBuggy");case 7:return TEXT("MagnetTow");default:return nullptr;}}
 inline bool Supports(int32 Kind){return Family(Kind)!=nullptr;}
 inline FString MaterialPath(int32 Kind){return Kind==13?TEXT("/Game/Vehicles/Cosmetics/M_MuscleStyles.M_MuscleStyles"):FString::Printf(TEXT("/Game/Vehicles/Cosmetics/M_%sStyles.M_%sStyles"),Family(Kind)?Family(Kind):TEXT(""),Family(Kind)?Family(Kind):TEXT(""));}
 inline FString OriginalMaterialPath(int32 Kind){if(Kind==18||Kind==21||Kind==22||Kind==23||Kind==24||Kind==25)return FString::Printf(TEXT("/Game/Vehicles/%s/M_%s_Body.M_%s_Body"),Family(Kind),Family(Kind),Family(Kind));if(Kind==20)return TEXT("/Game/Vehicles/Kometa/M_Kometa_Body.M_Kometa_Body");if(Kind==19)return TEXT("/Game/Vehicles/Bizon/M_Bizon_Body.M_Bizon_Body");if(Kind==17)return TEXT("/Game/Vehicles/Ricochet/M_Ricochet_Body.M_Ricochet_Body");if(Kind==16)return TEXT("/Game/Vehicles/Hornet/M_Hornet_Body.M_Hornet_Body");if(Kind==15)return TEXT("/Game/Vehicles/Vector/M_Vector_Body.M_Vector_Body");if(Kind==14)return TEXT("/Game/Vehicles/Barracuda/M_Barracuda_Body.M_Barracuda_Body");return FString::Printf(TEXT("/Game/Vehicles/IntegratedFleet/%s/M_Body.M_Body"),Family(Kind)?Family(Kind):TEXT(""));}
 inline bool IsOriginalMaterial(int32 Kind,const FString& Path){return Path==OriginalMaterialPath(Kind)||(Kind==25&&Path==TEXT("/Game/Vehicles/Baklan/M_Baklan_FrontWheel.M_Baklan_FrontWheel"))||(Kind==24&&Path==TEXT("/Game/Vehicles/Poloz/M_Poloz_FrontWheel.M_Poloz_FrontWheel"))||(Kind==18&&(Path==TEXT("/Game/Vehicles/Klyk/M_Klyk_FrontWheel.M_Klyk_FrontWheel")||Path==TEXT("/Game/Vehicles/Klyk/M_Klyk_RearWheel.M_Klyk_RearWheel")))||((Kind==21||Kind==22||Kind==23)&&Path==FString::Printf(TEXT("/Game/Vehicles/%s/M_%s_Wheel.M_%s_Wheel"),Family(Kind),Family(Kind),Family(Kind)))||(Kind==20&&Path==TEXT("/Game/Vehicles/Kometa/M_Kometa_Wheel.M_Kometa_Wheel"))||(Kind==19&&Path==TEXT("/Game/Vehicles/Bizon/M_Bizon_Wheel.M_Bizon_Wheel"))||(Kind==17&&Path==TEXT("/Game/Vehicles/Ricochet/M_Ricochet_Wheel.M_Ricochet_Wheel"))||(Kind==16&&Path==TEXT("/Game/Vehicles/Hornet/M_Hornet_Wheel.M_Hornet_Wheel"))||(Kind==15&&Path==TEXT("/Game/Vehicles/Vector/M_Vector_Wheel.M_Vector_Wheel"))||(Kind==14&&Path==TEXT("/Game/Vehicles/Barracuda/M_Barracuda_Wheel.M_Barracuda_Wheel"));}
 inline const FStyle& Get(int32 Kind,int32 ID){
  static const FStyle Baklan[]={
   {TEXT("Базовый"),TEXT("Синий пикап с графитовыми арками."),FColor(25,57,207),FColor(69,82,99),FColor(226,220,195),FColor(25,57,207)},
   {TEXT("Карьерный спец"),TEXT("Серно-жёлтая эмаль, чёрные накладки и нумерация заводской бригады."),FColor(255,205,36),FColor(35,35,48),FColor(255,84,52),FColor(255,237,186)},
   {TEXT("Баха 86"),TEXT("Кремовый внедорожник с красно-оранжевыми дугами винтажного ралли-рейда."),FColor(255,240,207),FColor(142,22,40),FColor(239,57,32),FColor(255,153,33)},
   {TEXT("Патина"),TEXT("Нефритовый лак, тонкая медная гравировка и тёмные арки."),FColor(8,123,111),FColor(9,44,54),FColor(237,168,97),FColor(255,226,160)},
   {TEXT("Трафарет"),TEXT("Зимняя команда техподдержки. Лоскуты холодного камуфляжа и красные метки."),FColor(224,236,244),FColor(30,51,80),FColor(255,52,51),FColor(115,158,183)},
   {TEXT("Шёлковый путь"),TEXT("Вишнёвая эмаль, тёмный бархат и золотой орнамент из переплетённых звеньев."),FColor(159,18,54),FColor(38,14,36),FColor(237,169,82),FColor(255,224,162)},
   {TEXT("Форсажная бригада"),TEXT("Апельсиновый кузов, открытые жалюзи и чёрный пояс с гоночным индексом."),FColor(255,99,48),FColor(27,32,40),FColor(255,240,204),FColor(25,136,190)},
   {TEXT("Перелом"),TEXT("Кобальтовый лак с контрастным изломом по борту и искристым кантом."),FColor(35,65,175),FColor(19,25,50),FColor(77,237,217),FColor(255,248,220)},
   {TEXT("Студия 54"),TEXT("Тёмный металлик и цветная шелкография из тонких дуг на капоте и бортах."),FColor(36,35,50),FColor(170,37,107),FColor(253,83,106),FColor(255,176,56)},
  };
  static_assert(UE_ARRAY_COUNT(Baklan)==CountFor(25));
  static const FStyle Poloz[]={
   {TEXT("Базовый"),TEXT("Заводской красный кузов со светлой полосой."),FColor(170, 22, 35),FColor(229, 219, 190)},
   {TEXT("Кальдера"),TEXT("Обсидиановый кузов, алые разломы и янтарные потоки лавы."),FColor(24, 22, 29),FColor(255, 132, 26)},
   {TEXT("Абиссаль"),TEXT("Глубокий морской синий, бирюзовые волны и перламутровые гребни."),FColor(15, 35, 62),FColor(48, 211, 206)},
   {TEXT("Грозовой разряд"),TEXT("Ночной индиго и ветвящиеся золотые молнии."),FColor(35, 25, 77),FColor(255, 218, 69)},
   {TEXT("Полярный ветер"),TEXT("Жемчужная эмаль, ледяной синий и мятное полярное сияние."),FColor(224, 232, 223),FColor(74, 215, 190)},
   {TEXT("Дюнный Титан"),TEXT("Медный песчаник с плавными слоями золотых дюн."),FColor(118, 66, 40),FColor(236, 184, 99)},
   {TEXT("Туманность"),TEXT("Баклажановый космос, малиновые облака и бирюзовые звёзды."),FColor(35, 17, 60),FColor(222, 74, 168)},
   {TEXT("Затмение"),TEXT("Чёрная эмаль и огненно-золотые кольца вокруг тёмного ядра."),FColor(22, 21, 27),FColor(255, 174, 27)},
   {TEXT("Солнечная корона"),TEXT("Светлая основа с алыми протуберанцами и золотой короной."),FColor(235, 222, 191),FColor(255, 143, 26)},
  };
  static_assert(UE_ARRAY_COUNT(Poloz)==CountFor(24));
  static const FStyle Klyk[]={
   {TEXT("Базовый"),TEXT("Заводская бирюзовая окраска с бронзовыми деталями."),FColor(24,234,190),FColor(137,90,61),FColor(35,49,55),FColor(137,90,61)},
   {TEXT("Арктический резец"),TEXT("Полярно-синий кузов, белые зубцы и коралловая линия реза."),FColor(25,62,89),FColor(232,235,221),FColor(242,111,82),FColor(232,235,221)},
   {TEXT("Ротор"),TEXT("Тёплая слоновая кость, оранжевые лопасти и графитовая ступица."),FColor(225,217,189),FColor(198,75,39),FColor(36,46,55),FColor(198,75,39)},
   {TEXT("Гелиограф"),TEXT("Тёмный индиго, золотая солнечная розетка и тонкие лучи."),FColor(36,30,72),FColor(233,169,83),FColor(247,232,167),FColor(233,169,83)},
   {TEXT("Малиновый шум"),TEXT("Сливовый кузов, малиновый эквалайзер и ледяные засечки."),FColor(53,28,58),FColor(241,76,131),FColor(134,216,209),FColor(241,76,131)},
   {TEXT("Терра ралли"),TEXT("Хвойная эмаль, топографические линии и оранжевая маршрутная метка."),FColor(35,63,62),FColor(168,201,173),FColor(242,145,79),FColor(168,201,173)},
   {TEXT("Ночная смена"),TEXT("Светлый алюминий, угольный шахматный флаг и сигнальный красный."),FColor(215,213,203),FColor(41,46,55),FColor(196,59,69),FColor(41,46,55)},
   {TEXT("Василиск"),TEXT("Нефритовые чешуйки на чёрной эмали и медный глаз."),FColor(24,43,48),FColor(69,166,149),FColor(210,153,76),FColor(69,166,149)},
   {TEXT("Фарватер"),TEXT("Синие и песочные волны, белая навигационная звезда."),FColor(32,74,114),FColor(232,193,143),FColor(243,233,206),FColor(232,193,143)},
  };
  static const FStyle RocketVan[]={
   {TEXT("Базовый"),TEXT("Красный кузов и светлые ракеты."),FColor(228,37,37),FColor(232,222,199)},
   {TEXT("Полярный"),TEXT("Светлый кузов, тёмно-синие панели и бирюзовая диагональ."),FColor(238,230,213),FColor(24,50,79),FColor(25,187,209),FColor(33,71,104)},
   {TEXT("Пламя"),TEXT("Графитовый кузов с оранжевыми языками пламени."),FColor(40,45,50),FColor(236,104,27),FColor(245,170,57),FColor(236,104,27)},
   {TEXT("Космос"),TEXT("Сливовая окраска с серебряными орбитами и звёздами."),FColor(80,32,68),FColor(152,82,172),FColor(203,210,221),FColor(188,197,208)},
   {TEXT("Гроза"),TEXT("Кобальтовые панели, жёлтые разряды и тёмные полосы."),FColor(25,74,161),FColor(237,189,59),FColor(230,223,201),FColor(237,189,59)},
   {TEXT("Спасатель"),TEXT("Светлый кузов с красными полосами и служебными шевронами."),FColor(221,213,195),FColor(185,40,45),FColor(48,55,65),FColor(185,40,45)},
   {TEXT("Реактор"),TEXT("Тёмный кузов, зелёные панели и тонкие сигнальные линии."),FColor(36,45,48),FColor(162,189,58),FColor(194,211,123),FColor(162,189,58)},
  };
  static const FStyle ArmoredBuggy[]={
   {TEXT("Базовый"),TEXT("Красные бронепанели и тёмный центральный панцирь."),FColor(203,48,51),FColor(36,43,48)},
   {TEXT("Песок"),TEXT("Песочные бронепанели с графитовыми и оранжевыми акцентами."),FColor(211,186,141),FColor(52,56,58),FColor(215,110,44),FColor(211,186,141)},
   {TEXT("Яд"),TEXT("Тёмная броня с оливково-лаймовыми панелями и полосами."),FColor(134,155,50),FColor(38,45,48),FColor(195,211,75),FColor(167,187,63)},
   {TEXT("Сапфир"),TEXT("Кобальтовая броня, светлый центральный панцирь и медные акценты."),FColor(28,83,182),FColor(217,214,201),FColor(181,120,67),FColor(28,83,182)},
   {TEXT("Магма"),TEXT("Тёмная броня с красно-оранжевым рисунком раскалённых трещин."),FColor(48,37,43),FColor(32,30,36),FColor(229,101,48),FColor(185,75,44)},
   {TEXT("Ледник"),TEXT("Серо-голубая броня с угловатым светлым камуфляжем."),FColor(156,174,187),FColor(43,73,98),FColor(224,229,223),FColor(65,107,136)},
   {TEXT("Бронза"),TEXT("Бронзовые панели, графитовый панцирь и тонкие тёмные линии."),FColor(167,121,69),FColor(40,44,48),FColor(217,187,137),FColor(186,146,93)},
  };
  static const FStyle KlinRaceBuggy[]={
   {TEXT("Базовый"),TEXT("Светлый корпус с фиолетовыми гоночными полосами."),FColor(232,227,215),FColor(146,53,206)},
   {TEXT("Ретро"),TEXT("Тёплая светлая основа и бордовая гоночная полоса."),FColor(230,220,198),FColor(123,36,58),FColor(182,130,112),FColor(123,36,58)},
   {TEXT("Импульс"),TEXT("Графитовые панели и яркие бирюзовые акценты."),FColor(48,60,68),FColor(20,189,208),FColor(203,213,213),FColor(20,189,208)},
   {TEXT("Мандарин"),TEXT("Оранжевый кузов, синие панели и светлые двойные полосы."),FColor(232,118,40),FColor(23,59,101),FColor(238,224,180),FColor(23,59,101)},
   {TEXT("Лайм"),TEXT("Тёмный корпус, лаймовые полосы и светлые геометрические акценты."),FColor(40,51,54),FColor(169,201,61),FColor(221,220,201),FColor(169,201,61)},
   {TEXT("Фарфор"),TEXT("Светлый корпус с ультрамариновыми полосами и медными деталями."),FColor(229,225,212),FColor(41,74,161),FColor(188,125,74),FColor(41,74,161)},
   {TEXT("Закат"),TEXT("Малиновый кузов, оранжевая графика и тёмные боковые панели."),FColor(143,49,91),FColor(227,138,56),FColor(51,53,70),FColor(227,138,56)},
  };
  static const FStyle MagnetTow[]={
   {TEXT("Базовый"),TEXT("Жёлтый кузов и тёмное шасси."),FColor(216,173,36),FColor(43,48,50)},
   {TEXT("Спасатель"),TEXT("Светлая кабина с красными панелями и сигнальными полосами."),FColor(227,221,206),FColor(188,48,56),FColor(53,59,63),FColor(188,48,56)},
   {TEXT("Порт"),TEXT("Бирюзовый кузов, кремовая крыша и оранжевые акценты."),FColor(33,105,118),FColor(227,214,183),FColor(215,138,49),FColor(220,205,173)},
   {TEXT("Медь"),TEXT("Графитовый кузов с медными панелями и крановой стрелой."),FColor(50,59,66),FColor(174,116,69),FColor(208,161,117),FColor(174,116,69)},
   {TEXT("Полярник"),TEXT("Светло-серый кузов, синие панели и холодные светлые полосы."),FColor(195,205,210),FColor(51,91,140),FColor(233,229,216),FColor(51,91,140)},
   {TEXT("Ночной"),TEXT("Тёмно-синяя кабина с янтарной стрелой и тонкими полосами."),FColor(36,53,74),FColor(196,151,59),FColor(225,214,186),FColor(196,151,59)},
   {TEXT("Ралли"),TEXT("Жёлтая окраска, графитовые панели и клетчатые акценты."),FColor(222,182,48),FColor(50,56,62),FColor(220,220,205),FColor(222,182,48)},
  };
  static const FStyle Virazh[]={
   {TEXT("Базовый"),TEXT("Кремовый кузов, фиолетовое антикрыло и лаймовые диски."),FColor(235,222,188),FColor(140,75,184)},
   {TEXT("Полярная вуаль"),TEXT("На тёмной хвое переливаются ленты сияния."),FColor(19,61,59),FColor(146,225,187)},
   {TEXT("Кинцуги"),TEXT("Фарфор и индиго соединяют золотые жилки."),FColor(235,221,204),FColor(199,158,69)},
   {TEXT("Грозовой фронт"),TEXT("По сливовой эмали ветвится сине-белая молния."),FColor(70,38,79),FColor(130,189,255)},
   {TEXT("Красный перевал"),TEXT("Абрикосовое солнце садится за горный хребет."),FColor(215,105,79),FColor(244,189,120)},
   {TEXT("Спектр"),TEXT("Графитовая эмаль, призма и расходящиеся полосы спектра."),FColor(33,38,67),FColor(164,232,224),FColor(235,111,155),FColor(164,232,224)},
   {TEXT("Чёрный флаг"),TEXT("Тёплый белый, чёрная гоночная клетка и киноварный кант."),FColor(233,223,205),FColor(35,36,44),FColor(227,79,61),FColor(35,36,44)},
   {TEXT("Лазурный фарфор"),TEXT("Кобальтовый орнамент и тонкий медный кант на фарфоровой эмали."),FColor(240,229,203),FColor(40,71,121),FColor(180,121,74),FColor(40,71,121)},
   {TEXT("Стрижи"),TEXT("Гоночная клетка переходит в стаю стрижей."),FColor(23,54,136),FColor(238,226,198)},
  };
  static_assert(UE_ARRAY_COUNT(Virazh)==CountFor(21));
  static const FStyle Tesak[]={
   {TEXT("Базовый"),TEXT("Фиолетовый пикап с красными диагоналями и светлыми дисками."),FColor(133,60,164),FColor(239,68,44),FColor(236,227,183),FColor(239,68,44)},
   {TEXT("Перигей"),TEXT("Огненный метеор и медная дуга на обсидиановом кузове."),FColor(37,33,43),FColor(228,80,27),FColor(255,198,93),FColor(228,80,27)},
   {TEXT("Золотой сокол"),TEXT("Золотая птица на бордовом лаке, кремовые линии на бортах."),FColor(104,28,55),FColor(216,166,79),FColor(243,222,193),FColor(216,166,79)},
   {TEXT("Девятый вал"),TEXT("Нефритовая волна, морская пена и киноварное солнце."),FColor(18,79,85),FColor(83,201,162),FColor(247,109,69),FColor(83,201,162)},
   {TEXT("Амплитуда"),TEXT("Малиновые и голубые волны на чернильно-синем кузове."),FColor(45,39,84),FColor(238,67,153),FColor(65,200,239),FColor(238,67,153)},
   {TEXT("Клетчатый флаг"),TEXT("Светлая эмаль, финишная клетка и оранжевая полоса."),FColor(200,196,175),FColor(227,104,37),FColor(48,51,58),FColor(227,104,37)},
   {TEXT("Медный хребет"),TEXT("Медные горизонтали горного хребта на бирюзовом лаке."),FColor(36,68,67),FColor(207,130,78),FColor(227,211,171),FColor(207,130,78)},
   {TEXT("Дисперсия"),TEXT("Цветные грани призмы расходятся по графитовым панелям."),FColor(48,43,64),FColor(161,102,238),FColor(65,189,207),FColor(161,102,238)},
   {TEXT("Грозовой разряд"),TEXT("Серебряная молния прорезает ультрафиолетовую тучу."),FColor(32,44,82),FColor(119,113,237),FColor(160,235,239),FColor(119,113,237)},
  };
  static_assert(UE_ARRAY_COUNT(Tesak)==CountFor(23));
  static const FStyle Forsazh[]={
   {TEXT("Базовый"),TEXT("Зелёный раллийный хэтчбек со светлой крышей."),FColor(34,131,81),FColor(234,202,135)},
   {TEXT("Солнечная охота"),TEXT("Золотой гепард оставляет на бортах охристый след."),FColor(37,29,49),FColor(235,168,68)},
   {TEXT("Коралловый риф"),TEXT("На глубоком морском фоне раскрывается спираль наутилуса."),FColor(16,55,65),FColor(247,118,104)},
   {TEXT("Ночной экспресс"),TEXT("Розовый закат, поезд и огни ночного города."),FColor(34,24,54),FColor(244,90,150)},
   {TEXT("Громовая птица"),TEXT("Бронзовые крылья и бирюзовая молния на бордовом лаке."),FColor(89,34,38),FColor(237,211,159)},
   {TEXT("Белый тигр"),TEXT("Светлая тигриная маска и полосы цвета сланца."),FColor(39,51,70),FColor(244,229,207)},
   {TEXT("Красная смена"),TEXT("Кремовая эмблема сокола и гоночная клетка."),FColor(179,50,48),FColor(246,223,171)},
   {TEXT("Лунный шёлк"),TEXT("Мятные крылья с сапфировыми глазками и медными жилками."),FColor(23,60,55),FColor(193,217,143)},
   {TEXT("Обсидиан"),TEXT("Лавовые потоки раскалывают тёмный вулканический камень."),FColor(41,29,39),FColor(244,138,56)},
  };
  static_assert(UE_ARRAY_COUNT(Forsazh)==CountFor(22));
  static const FStyle Kometa[]={
   {TEXT("Базовый"),TEXT("Заводской фиолетовый кузов со светлыми панелями."),FColor(113,64,152),FColor(239,225,188)},
   {TEXT("Ионный хвост"),TEXT("Ледяное ядро кометы и длинный разветвлённый бирюзовый хвост на ночном индиго."),FColor(23,27,73),FColor(68,207,212),FColor(245,226,174),FColor(68,207,212)},
   {TEXT("Горизонт событий"),TEXT("Обсидиановая эмаль. Тонкие золотые нити огибают тёмное ядро."),FColor(21,18,27),FColor(236,139,41)},
   {TEXT("Ронин"),TEXT("Вишнёвый лак, маска кицунэ на капоте и киноварные росчерки на бортах."),FColor(104,18,44),FColor(245,211,161)},
   {TEXT("Манта"),TEXT("Глубокий индиго, бирюзовая манта на капоте и светлые гребни волн вдоль бортов."),FColor(24,45,79),FColor(64,225,199)},
   {TEXT("Тепловой след"),TEXT("По графитовому кузову расходятся оранжевые и жёлтые тепловые контуры."),FColor(40,36,42),FColor(255,163,30)},
   {TEXT("Зелёная волна"),TEXT("Фисташковые и коралловые волны на тёмно-зелёной эмали."),FColor(22,74,63),FColor(179,217,132)},
   {TEXT("Медная стрела"),TEXT("Медные лучи и тонкие линии на кузове цвета тёмной морской волны."),FColor(23,68,76),FColor(211,139,84)},
   {TEXT("Радиопомеха"),TEXT("Кобальтовые, коралловые и кремовые блоки складываются в прерывистый сигнал."),FColor(34,53,138),FColor(242,112,96)},
  };
  static_assert(UE_ARRAY_COUNT(Kometa)==CountFor(20));
  static const FStyle Bizon[]={
   {TEXT("Базовый"),TEXT("Зелёный пикап с песочными панелями и оранжевыми дисками."),FColor(25,103,54),FColor(215,204,159)},
   {TEXT("Разлом"),TEXT("Ультрафиолетовый кузов. Бело-голубая молния раздваивается на двери и проходит по капоту."),FColor(52,32,85),FColor(85,66,173),FColor(183,250,255),FColor(146,144,196)},
   {TEXT("Косатка"),TEXT("Чернильная спина, белое пятно за кабиной и длинный бирюзовый изгиб вдоль порогов."),FColor(21,39,51),FColor(240,236,221),FColor(53,208,192),FColor(212,213,203)},
   {TEXT("Рейд 88"),TEXT("Раллийная охра, тёмно-синие крылья и стартовый номер на светлой двери."),FColor(245,173,50),FColor(34,60,96),FColor(246,233,199),FColor(231,215,181)},
   {TEXT("Сапсан"),TEXT("Серебристый пикап с тремя кобальтовыми маховыми перьями и красной законцовкой."),FColor(211,216,222),FColor(38,75,160),FColor(237,87,69),FColor(100,124,155)},
   {TEXT("Гризли"),TEXT("Хвойная кабина, рыжий борт и три широких следа когтей до металла."),FColor(33,73,65),FColor(175,81,45),FColor(241,210,162),FColor(146,116,84)},
   {TEXT("Авиапочта"),TEXT("Сливочная эмаль, красно-синяя воздушная лента и крылатая марка на двери."),FColor(238,225,188),FColor(183,49,67),FColor(35,75,112),FColor(196,69,72)},
   {TEXT("Белый рог"),TEXT("Графит и тёплое серебро. Над задней аркой расходятся острые рога."),FColor(57,53,64),FColor(216,201,173),FColor(181,71,54),FColor(164,154,136)},
   {TEXT("Хот-род"),TEXT("Вишнёвый лак и широкие золотые языки пламени от передних крыльев к кабине."),FColor(100,26,54),FColor(229,75,48),FColor(255,211,105),FColor(211,145,83)},
  };
  static_assert(UE_ARRAY_COUNT(Bizon)==CountFor(19));
  static const FStyle Ricochet[]={
   {TEXT("Базовый"),TEXT("Светлый раллийный кузов, зелёные панели и оранжевые диски."),FColor(226,222,204),FColor(57,145,70)},
   {TEXT("Звуковой удар"),TEXT("Индиго, бирюзовые звуковые волны и малиновая линия пульса."),FColor(56,31,103),FColor(37,222,220),FColor(243,33,151),FColor(42,190,187)},
   {TEXT("Метеор"),TEXT("Киноварные крылья и янтарный след на сланцевом кузове."),FColor(86,80,82),FColor(229,56,39),FColor(250,164,41),FColor(48,47,49)},
   {TEXT("Полюс"),TEXT("Белая эмаль, ледяные контуры и синяя полоса на капоте."),FColor(235,233,219),FColor(53,132,197),FColor(34,72,155),FColor(141,203,222)},
   {TEXT("Пинбол"),TEXT("Баклажановый кузов, оранжевый рикошет и сливочная мишень на двери."),FColor(86,29,70),FColor(237,112,26),FColor(248,224,181),FColor(233,214,176)},
   {TEXT("Кинцуги"),TEXT("Вишнёвый лак и золотистые прожилки на пыльно-розовых крыльях."),FColor(72,22,37),FColor(166,90,89),FColor(213,174,99),FColor(181,132,68)},
   {TEXT("Параллакс"),TEXT("Серебристый кузов и смещённые кобальтовые и фиолетовые грани."),FColor(192,202,210),FColor(40,75,184),FColor(149,48,224),FColor(45,73,200)},
   {TEXT("Мираж"),TEXT("Песочные волны и бирюзовые дюны с медными дисками."),FColor(229,209,165),FColor(30,116,117),FColor(238,178,111),FColor(185,116,62)},
   {TEXT("Затмение"),TEXT("Ночной синий, коралловый диск на крыле и тонкая орбита на боку."),FColor(20,43,73),FColor(208,41,47),FColor(253,84,67),FColor(237,62,55)},
  };
  static_assert(UE_ARRAY_COUNT(Ricochet)==CountFor(17));
  static const FStyle Hornet[]={
   {TEXT("Базовый"),TEXT("Жёлтые крылья, бирюзовые бамперы и диски."),FColor(242,184,37),FColor(28,89,98)},
   {TEXT("Ионный след"),TEXT("Фиолетовый кузов с мятными стрелами на бортах."),FColor(38,31,91),FColor(25,43,87),FColor(81,244,197),FColor(65,221,194)},
   {TEXT("Вспышка"),TEXT("Бордовые панели и оранжевое солнце на дверях."),FColor(147,34,29),FColor(245,107,16),FColor(255,196,48),FColor(255,132,25)},
   {TEXT("Лунное эхо"),TEXT("Слоновая кость и лиловые дуги над колёсами."),FColor(234,222,198),FColor(88,45,90),FColor(162,98,160),FColor(141,72,137)},
   {TEXT("Призма"),TEXT("Кобальтовые и малиновые грани на графитовой основе."),FColor(32,34,45),FColor(21,87,209),FColor(231,18,137),FColor(33,101,232)},
   {TEXT("Контур"),TEXT("Тёмный нефрит с лаймовыми дорожками и узлами."),FColor(13,70,71),FColor(23,97,96),FColor(174,238,29),FColor(35,146,140)},
   {TEXT("Красный гигант"),TEXT("Бордовый лак, медные крылья и звезда на борту."),FColor(100,24,35),FColor(211,138,106),FColor(255,216,166),FColor(161,53,59)},
   {TEXT("Улей"),TEXT("Янтарные соты и чёрные перевязи на медово-жёлтых бортах."),FColor(246,169,37),FColor(47,50,54),FColor(220,131,20),FColor(203,146,46)},
   {TEXT("Шершень"),TEXT("Медные клинья на капоте, крупные соты на дверях и чёрное жало на жёлтой корме."),FColor(248,179,31),FColor(35,37,45),FColor(218,99,34),FColor(185,89,39)},
   {TEXT("Чёрное жало"),TEXT("Обсидиановый кузов, золотые соты и тонкие линии, сходящиеся под спойлером."),FColor(32,31,37),FColor(54,55,65),FColor(250,177,52),FColor(223,152,42)},
  };
  static_assert(UE_ARRAY_COUNT(Hornet)==CountFor(16));
  static const FStyle Vector[]={
   {TEXT("Базовый"),TEXT("Бирюзовый кузов, синие панели и светлые арки."),FColor(22,191,205),FColor(29,65,124),FColor(235,224,203),FColor(105,220,220)},
   {TEXT("Полярник"),TEXT("Жемчужные панели, тёмно-синяя крыша и ледяные полосы."),FColor(230,225,211),FColor(20,37,62),FColor(66,193,222),FColor(176,214,223)},
   {TEXT("Кислота"),TEXT("Графит, лаймовые арки и угловатые гоночные стрелы."),FColor(39,46,49),FColor(183,220,36),FColor(193,232,44),FColor(180,221,32)},
   {TEXT("Кобальт"),TEXT("Синий кузов, серебристые арки и полоса с жёлтым кантом."),FColor(30,73,176),FColor(197,207,216),FColor(239,192,39),FColor(238,190,36)},
   {TEXT("Багрянец"),TEXT("Вишнёвый кузов, кремовые арки и двойные светлые полосы."),FColor(166,24,48),FColor(233,218,185),FColor(36,37,43),FColor(229,216,186)},
   {TEXT("Медный шторм"),TEXT("Сланцево-серый кузов с медными арками и диагоналями."),FColor(75,89,100),FColor(192,103,51),FColor(31,38,45),FColor(194,111,61)},
   {TEXT("Пульсар"),TEXT("Баклажановый кузов, бирюза и малиновые геометрические акценты."),FColor(54,24,63),FColor(27,193,195),FColor(210,45,131),FColor(26,199,202)},
  };
  static const FStyle Barracuda[]={
   {TEXT("Базовый"),TEXT("Красный кузов с белыми двойными полосами."),FColor(218,28,29),FColor(232,229,215)},
   {TEXT("Графит"),TEXT("Графитовый кузов, янтарные гоночные полосы и боковой акцент."),FColor(44,48,53),FColor(223,151,40),FColor(235,183,72),FColor(94,98,101)},
   {TEXT("Кобальт"),TEXT("Глубокий синий, серебристые двойные полосы и ледяной кант."),FColor(26,68,155),FColor(220,229,231),FColor(67,181,220),FColor(191,205,213)},
   {TEXT("Мята"),TEXT("Бирюзовый кузов, кремовая крыша и светлая боковая полоса."),FColor(43,165,156),FColor(234,223,193),FColor(45,55,57),FColor(206,205,187)},
   {TEXT("Слива"),TEXT("Сливовый кузов, медные диагонали и графитовая крыша."),FColor(88,40,86),FColor(188,130,70),FColor(36,39,45),FColor(174,120,67)},
   {TEXT("Песок"),TEXT("Песочный кузов, бордовые нижние панели и тонкие полосы."),FColor(218,197,157),FColor(108,39,44),FColor(66,51,48),FColor(121,111,94)},
   {TEXT("Жар"),TEXT("Оранжевая эмаль, графитовые капот и крыша, кремовые акценты."),FColor(214,84,31),FColor(36,39,43),FColor(239,218,178),FColor(79,81,84)},
  };
  const int32 Index=IsValid(Kind,ID)?ID:0;switch(Kind){
   case 25:return Baklan[Index];
   case 24:return Poloz[Index];
   case 23:return Tesak[Index];
   case 22:return Forsazh[Index];
   case 21:return Virazh[Index];
   case 20:return Kometa[Index];
   case 19:return Bizon[Index];
   case 18:return Klyk[Index];
   case 17:return Ricochet[Index];
   case 16:return Hornet[Index];
   case 15:return Vector[Index];
   case 14:return Barracuda[Index];
   case 1:return RocketVan[Index];
   case 12:return ArmoredBuggy[Index];
   case 11:return KlinRaceBuggy[Index];
   case 7:return MagnetTow[Index];
   default:return Muscle(Index);}
 }
 inline const FStyle& Get(int32 ID){return Muscle(ID);}
}
