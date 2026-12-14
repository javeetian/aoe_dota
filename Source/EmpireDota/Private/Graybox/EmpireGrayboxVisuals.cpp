#include "Graybox/EmpireGrayboxVisuals.h"

#include "Animation/AnimSequence.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Graybox/GrayboxMap.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ObjectKey.h"
#include "UObject/Package.h"
#include "UObject/SoftObjectPath.h"

namespace EmpireGrayboxVisuals
{
namespace
{
using enum EShape;

constexpr FColor Ink(43, 48, 57);
constexpr FColor Slate(83, 101, 121);
constexpr FColor Stone(158, 162, 157);
constexpr FColor Limestone(202, 189, 154);
constexpr FColor Iron(115, 139, 158);
constexpr FColor Steel(202, 222, 226);
constexpr FColor Oak(114, 76, 52);
constexpr FColor Timber(170, 114, 69);
constexpr FColor Straw(225, 175, 83);
constexpr FColor Gold(248, 198, 88);
constexpr FColor Skin(202, 151, 110);
constexpr FColor Blue(43, 107, 178);
constexpr FColor Azure(88, 194, 215);
constexpr FColor Teal(54, 140, 123);
constexpr FColor Leaf(66, 116, 67);
constexpr FColor Violet(117, 92, 176);
constexpr FColor Rust(160, 57, 48);
constexpr FColor Ember(238, 103, 70);

struct FBuilder
{
    FKit Parts;

    void Add(EShape Shape, FVector At, FVector Size, FColor Color,
        FRotator Rotation = FRotator::ZeroRotator, ELayer Layer = ELayer::Body)
    {
        Parts.Add({Shape, Layer, FTransform(Rotation, At, Size / 100.0), Color});
    }

    void Box(FVector At, FVector Size, FColor Color, ELayer Layer = ELayer::Body)
    {
        Add(Cube, At, Size, Color, FRotator::ZeroRotator, Layer);
    }

    // Blocks point along their local X; stock cylinders and cones point up local Z.
    void Beam(FVector From, FVector To, double Width, FColor Color, EShape Shape = Cube)
    {
        const FVector Delta = To - From;
        const double Length = Delta.Size();
        if (Length <= UE_SMALL_NUMBER)
        {
            return;
        }
        const bool bBlock = Shape == Cube;
        const FVector Axis = bBlock ? FVector::ForwardVector : FVector::UpVector;
        const FVector Size = bBlock ? FVector(Length, Width, Width) : FVector(Width, Width, Length);
        Parts.Add({Shape, ELayer::Body, FTransform(FQuat::FindBetweenNormals(Axis, Delta / Length),
            (From + To) * 0.5, Size / 100.0), Color});
    }
};

void Footman(FBuilder& B, FColor Coat, FColor Shoulder)
{
    for (const double Side : {-1.0, 1.0})
    {
        const ELayer Stride = Side < 0 ? ELayer::LeftStride : ELayer::RightStride;
        B.Box({3, Side * 10, 7}, {21, 14, 14}, Ink, Stride);
        B.Box({-1, Side * 10, 22}, {13, 12, 21}, Slate, Stride);
        B.Add(Sphere, {1, Side * 18, 54}, {22, 16, 20}, Shoulder);
        B.Add(Cube, {8, Side * 21, 44}, {13, 11, 21}, Coat, {24, 0, 0});
    }
    B.Add(Sphere, {-1, 0, 46}, {30, 36, 39}, Coat);
    B.Box({-1, 0, 34}, {25, 30, 6}, Oak);
    B.Add(Sphere, {2, 0, 70}, {24, 23, 24}, Skin);
}

void Farmer(FBuilder& B, const FEmpirePieceState& State)
{
    Footman(B, Teal, {108, 167, 130});
    B.Add(Cylinder, {1, 0, 77}, {49, 45, 5}, Straw);
    B.Add(Cone, {0, 0, 82}, {33, 31, 17}, Gold);
    B.Add(Cylinder, {-18, 0, 45}, {23, 26, 29}, Oak, {17, 0, 0});
    B.Box({-25, 0, 48}, {5, 28, 8}, Straw);
    B.Beam({-12, 31, 19}, {35, 29, 66}, 5, Timber, Cylinder);
    B.Add(Cube, {36, 29, 63}, {8, 24, 7}, Steel, {-24, 0, 0});

    if (State.CarriedAmount > 0 && State.CarriedResource != EEmpireResourceKind::None)
    {
        if (State.CarriedResource == EEmpireResourceKind::Wood)
        {
            for (const double Y : {-7.0, 0.0, 7.0})
            {
                B.Beam({-23, Y, 43}, {-13, Y, 67}, 7, Timber, Cylinder);
            }
        }
        else
        {
            const FColor Cargo = State.CarriedResource == EEmpireResourceKind::Food
                ? FColor(220, 91, 137) : Gold;
            B.Add(Sphere, {-16, -5, 60}, {13, 12, 15}, Cargo);
            B.Add(Sphere, {-17, 6, 60}, {12, 13, 12}, Cargo);
        }
    }
}

void Sword(FBuilder& B)
{
    // French royal swordsman: blue coat, gold cape/crest, kite shield.
    Footman(B, Blue, Gold);
    B.Add(Cube, {-10, 0, 46}, {8, 30, 40}, Gold); // cape panel
    B.Add(Sphere, {0, 0, 75}, {27, 28, 23}, Steel);
    B.Box({11, 0, 73}, {5, 22, 5}, Ink);
    B.Add(Cube, {0, 0, 88}, {8, 8, 10}, Gold); // crest
    B.Add(Cube, {11, -23, 51}, {8, 28, 35}, Blue, {-28, -24, 0});
    B.Add(Cube, {15, -25, 53}, {6, 11, 20}, Azure, {-28, -24, 0});
    B.Add(Cube, {17, -24, 55}, {4, 8, 8}, Gold, {-28, -24, 0}); // shield boss
    B.Beam({13, 27, 44}, {60, 33, 75}, 8, Steel);
    B.Beam({20, 19, 47}, {16, 36, 51}, 5, Gold);
}

void Spear(FBuilder& B)
{
    Footman(B, {52, 124, 152}, Teal);
    B.Add(Cone, {0, 0, 78}, {28, 27, 31}, Iron);
    B.Add(Cylinder, {7, -25, 52}, {34, 34, 7}, Teal, {-62, -24, 0});
    B.Add(Cylinder, {10, -26, 54}, {13, 13, 9}, Gold, {-62, -24, 0});
    B.Beam({-53, 26, 30}, {53, 28, 56}, 5, Timber, Cylinder);
    B.Beam({51, 28, 56}, {74, 28, 62}, 12, Steel, Cone);
    B.Add(Cube, {40, 27, 48}, {19, 4, 13}, Azure, {14, 0, 0});
}

void Archer(FBuilder& B, bool bEnemy = false)
{
    const FColor Coat = bEnemy ? Rust : Leaf;
    Footman(B, Coat, bEnemy ? Ember : FColor(112, 145, 75));
    B.Add(Sphere, {-4, 0, 72}, {28, 32, 31}, Coat);
    B.Box({-7, 0, 65}, {25, 32, 7}, bEnemy ? Ink : Teal);
    B.Beam({-17, -14, 37}, {-22, -9, 75}, 13, Oak, Cylinder);
    B.Beam({-22, -12, 61}, {-25, -12, 83}, 4, Gold);
    B.Beam({-19, -6, 62}, {-20, -4, 83}, 4, Steel);

    const FVector Bow[]{{14, -8, 30}, {27, -2, 40}, {34, 12, 54}, {27, 25, 68}, {14, 33, 81}};
    for (int32 Index = 1; Index < UE_ARRAY_COUNT(Bow); ++Index)
    {
        B.Beam(Bow[Index - 1], Bow[Index], 6, Straw);
    }
    B.Beam(Bow[0], Bow[UE_ARRAY_COUNT(Bow) - 1], 2.5, Steel);
}

void Knight(FBuilder& B, bool bEnemy = false)
{
    B.Add(Sphere, {-7, 0, 42}, {88, 48, 46}, {134, 91, 69});
    for (const double X : {-34.0, 22.0})
    {
        for (const double Y : {-14.0, 14.0})
        {
            const ELayer Stride = X * Y < 0 ? ELayer::LeftStride : ELayer::RightStride;
            B.Box({X, Y, 22}, {13, 12, 34}, Oak, Stride);
            B.Box({X + 2, Y, 6}, {17, 13, 12}, Ink, Stride);
        }
    }
    B.Add(Cube, {-48, 0, 33}, {11, 12, 33}, Ink, {-28, 0, 0});
    B.Add(Sphere, {25, 0, 58}, {35, 33, 58}, Timber, {28, 0, 0});
    B.Add(Sphere, {46, 0, 73}, {37, 26, 25}, Timber, {-19, 0, 0});
    B.Box({55, 0, 71}, {13, 21, 17}, Oak);
    for (const double Y : {-7.0, 7.0})
    {
        B.Add(Cone, {35, Y, 90}, {8, 8, 15}, Ink);
    }
    B.Box({-11, 0, 55}, {35, 52, 13}, bEnemy ? Rust : Blue);
    B.Box({-10, 0, 62}, {30, 36, 7}, Gold);
    B.Add(Sphere, {-7, 0, 77}, {24, 30, 32}, Iron);
    B.Add(Sphere, {-5, 0, 98}, {24, 26, 24}, Steel);
    B.Box({6, 0, 99}, {5, 18, 5}, Ink);
    B.Add(Cube, {-10, 0, 108}, {25, 7, 8}, bEnemy ? Ember : Azure, {-10, 0, 0});
    B.Beam({-5, 23, 63}, {29, 28, 111}, 6, Steel);
}

void Gable(FBuilder& B, double X, double Y, double Length, double HalfWidth, double Eave,
    double Ridge, FColor Roof, FColor Trim)
{
    for (const double Side : {-1.0, 1.0})
    {
        const FVector Slope(0, HalfWidth, Side * (Eave - Ridge));
        const FVector At(X, Y + Side * HalfWidth * 0.5, (Eave + Ridge) * 0.5);
        const FQuat Tilt = FQuat::FindBetweenNormals(FVector::RightVector, Slope.GetSafeNormal());
        B.Parts.Add({Cube, ELayer::Body, FTransform(Tilt, At, FVector(Length, Slope.Size(), 6) / 100.0), Roof});
        B.Box({X, Y + Side * HalfWidth, Eave - 1}, {Length, 5, 7}, Trim);
    }
    B.Box({X, Y, Ridge}, {Length + 2, 7, 6}, Trim);
}

void Ram(FBuilder& B)
{
    B.Box({-7, 0, 24}, {100, 54, 16}, Oak);
    for (const double X : {-39.0, 23.0})
    {
        for (const double Side : {-1.0, 1.0})
        {
            B.Beam({X, Side * 25, 16}, {X, Side * 37, 16}, 32, Ink, Cylinder);
            B.Beam({X, Side * 36, 16}, {X, Side * 41, 16}, 13, Gold, Cylinder);
            B.Box({X, Side * 24, 42}, {9, 9, 36}, Timber);
        }
    }
    B.Beam({-43, 0, 34}, {56, 0, 34}, 14, Timber);
    B.Beam({49, 0, 34}, {72, 0, 34}, 22, Iron, Cylinder);
    B.Beam({63, 0, 34}, {73, 0, 34}, 13, Steel, Cylinder);
    Gable(B, -8, 0, 102, 36, 55, 77, Oak, Blue);
}

void Guard(FBuilder& B)
{
    Footman(B, Violet, Gold);
    B.Add(Cube, {-13, 0, 42}, {9, 34, 37}, Violet, {-13, 0, 0});
    B.Add(Cylinder, {0, 0, 77}, {29, 29, 21}, Steel);
    B.Box({12, 0, 77}, {7, 23, 6}, Ink);
    B.Add(Cube, {-4, 0, 94}, {28, 8, 16}, Violet, {-19, 0, 0});
    B.Add(Cube, {16, -22, 44}, {10, 30, 53}, Slate, {-21, -19, 0});
    B.Add(Cube, {19, -22, 45}, {10, 24, 43}, Violet, {-21, -19, 0});
    B.Add(Cube, {25, -23, 48}, {4, 8, 40}, Gold, {-21, -19, 0});
    B.Beam({8, 26, 44}, {27, 29, 77}, 6, Oak);
    B.Add(Cube, {28, 29, 76}, {18, 17, 14}, Steel, {-20, 0, 28});
}

void Unit(FBuilder& B, const FEmpirePieceState& State)
{
    const bool bEnemy = State.Kind == EEmpirePieceKind::EnemyUnit;
    const bool bWide = State.Unit == EEmpireUnitType::Knight || State.Unit == EEmpireUnitType::Ram ||
        State.EnemyRole == EEmpireEnemyRole::Cavalry;
    const double Footing = bWide ? 61.0 : 55.0;
    B.Add(Cylinder, {0, 0, 0.5}, {Footing, Footing, 1}, bEnemy ? Rust : Blue,
        FRotator::ZeroRotator, ELayer::Ground);
    if (bEnemy)
    {
        if (State.EnemyRole == EEmpireEnemyRole::Cavalry)
        {
            Knight(B, true);
            return;
        }
        if (State.EnemyRole == EEmpireEnemyRole::Archer)
        {
            Archer(B, true);
            return;
        }
        Footman(B, Rust, Ember);
        B.Add(Cylinder, {0, 0, 77}, {28, 28, 10}, Ink);
        B.Box({10, 0, 79}, {10, 26, 6}, Ember);
        B.Beam({7, 26, 39}, {24, 31, 70}, 5, Oak);
        B.Add(Cube, {26, 31, 66}, {19, 10, 17}, Iron, {-26, 0, 0});
        return;
    }

    switch (State.Unit)
    {
    case EEmpireUnitType::Farmer: Farmer(B, State); break;
    case EEmpireUnitType::Swordsman: Sword(B); break;
    case EEmpireUnitType::Spearman: Spear(B); break;
    case EEmpireUnitType::Archer: Archer(B); break;
    case EEmpireUnitType::Knight: Knight(B); break;
    case EEmpireUnitType::Ram: Ram(B); break;
    case EEmpireUnitType::Guard: Guard(B); break;
    default: Footman(B, Blue, Iron); break;
    }
}

void Plot(FBuilder& B, FColor Border)
{
    B.Box({0, 0, 3}, {144, 144, 6}, Slate);
    B.Box({0, 0, 5}, {126, 126, 4}, {145, 130, 102});
    for (const double Side : {-1.0, 1.0})
    {
        B.Box({0, Side * 67, 6}, {142, 7, 5}, Stone);
        B.Box({Side * 67, 0, 6}, {7, 132, 5}, Stone);
        for (const double X : {-1.0, 1.0})
        {
            B.Box({X * 62, Side * 62, 8}, {17, 17, 8}, Border);
        }
    }
    for (const double X : {-28.0, 0.0, 28.0})
    {
        B.Box({X, 0, 7}, {18, 3, 1}, Limestone);
    }
}

void Scaffold(FBuilder& B)
{
    Plot(B, Straw);
    for (const double Y : {-53.0, 53.0})
    {
        for (const double X : {-53.0, 53.0})
        {
            B.Box({X, Y, 32}, {8, 8, 53}, Timber);
            B.Box({X, Y, 57}, {11, 11, 7}, Gold);
        }
        B.Beam({-53, Y, 15}, {53, Y, 51}, 6, Oak);
        B.Box({0, Y, 51}, {110, 7, 7}, Straw);
    }
    B.Box({0, 0, 11}, {103, 94, 8}, Stone);
    for (const double Y : {-22.0, -13.0, -4.0})
    {
        B.Box({28, Y, 20}, {48, 7, 9}, Timber);
    }
}

void Door(FBuilder& B, double X, double Y, double W, double H, FColor Trim)
{
    B.Box({X, Y, 10 + H * 0.5}, {5, W, H}, Ink);
    for (const double Side : {-1.0, 1.0})
    {
        B.Box({X + 2, Y + Side * (W * 0.5 + 2), 10 + H * 0.5}, {6, 6, H + 4}, Trim);
    }
    B.Box({X + 2, Y, 11 + H}, {7, W + 10, 6}, Trim);
}

void Banner(FBuilder& B, double X, double Y, double Top, double Drop, FColor Cloth, FColor Trim)
{
    B.Box({X, Y, Top - Drop * 0.5}, {4, 20, Drop}, Cloth);
    B.Box({X + 2, Y, Top - 6}, {3, 21, 5}, Trim);
    B.Box({X + 3, Y, Top - Drop * 0.55}, {3, 9, 9}, Trim);
}

void Foundation(FBuilder& B, FColor Base = Slate)
{
    B.Box({0, 0, 5}, {146, 146, 10}, Base);
}

void Barracks(FBuilder& B)
{
    B.Box({0, 0, 40}, {118, 100, 63}, Stone);
    B.Box({0, 0, 72}, {117, 70, 13}, Oak);
    Gable(B, 0, 0, 136, 59, 73, 108, {152, 86, 65}, Blue);
    Door(B, 61, 0, 36, 49, Limestone);
    B.Box({61, 0, 85}, {8, 36, 24}, Oak);
    B.Beam({65, -12, 78}, {65, 12, 101}, 6, Steel);
    B.Beam({66, 12, 78}, {66, -12, 101}, 6, Gold);
    for (const double X : {-40.0, 0.0, 40.0})
    {
        B.Box({X, 0, 23}, {7, 105, 12}, Slate);
    }
}

void ArcheryRange(FBuilder& B)
{
    B.Box({0, 0, 11}, {128, 128, 4}, {184, 159, 111});
    for (const double Y : {-59.0, 59.0})
    {
        for (const double X : {-58.0, -22.0})
        {
            const double Height = X < -40 ? 56.0 : 70.0;
            B.Box({X, Y, 10 + Height * 0.5}, {8, 8, Height}, Timber);
        }
        B.Box({22, Y, 23}, {87, 5, 13}, Oak);
    }
    B.Add(Cube, {-41, 0, 70}, {57, 130, 7}, Leaf, {19, 0, 0});
    B.Box({-16, 0, 80}, {6, 130, 7}, Teal);
    for (const double Y : {-30.0, 30.0})
    {
        B.Box({49, Y, 29}, {9, 10, 37}, Timber);
        B.Add(Cylinder, {46, Y, 55}, {37, 37, 9}, Limestone, {-56, 0, 0});
        B.Add(Cylinder, {41, Y, 58}, {25, 25, 7}, Rust, {-56, 0, 0});
        B.Add(Cylinder, {37, Y, 60}, {11, 11, 5}, Gold, {-56, 0, 0});
        B.Box({0, Y, 14}, {55, 4, 2}, Limestone);
    }
}

void Stable(FBuilder& B)
{
    B.Box({-25, 0, 35}, {74, 109, 53}, Timber);
    Gable(B, -22, 0, 92, 63, 62, 91, Straw, Oak);
    Door(B, 14, 0, 35, 41, Oak);
    for (const double Y : {-53.0, 53.0})
    {
        B.Box({43, Y, 27}, {51, 6, 7}, Timber);
        B.Box({66, Y, 25}, {9, 9, 30}, Oak);
        B.Add(Cylinder, {42, Y * 0.58, 21}, {21, 21, 29}, Straw, {0, 0, 90});
    }
    B.Box({56, 0, 11}, {29, 45, 3}, Limestone);
}

void Workshop(FBuilder& B)
{
    B.Box({-11, 0, 35}, {107, 106, 52}, {124, 109, 101});
    B.Add(Cube, {-13, 0, 68}, {118, 120, 10}, Ink, {10, 0, 0});
    B.Box({-35, -26, 88}, {30, 31, 75}, Rust);
    B.Box({-35, -26, 125}, {37, 38, 9}, Oak);
    B.Box({-35, -26, 130}, {24, 25, 3}, Ink);
    Door(B, 45, -2, 34, 41, Timber);
    B.Box({61, 30, 21}, {12, 27, 23}, Oak);
    B.Box({59, 30, 34}, {25, 32, 8}, Steel);
    for (const double Y : {-43.0, 44.0})
    {
        B.Beam({47, Y, 25}, {55, Y, 25}, 28, Oak, Cylinder);
        B.Beam({55, Y, 25}, {59, Y, 25}, 11, Gold, Cylinder);
    }
}

void Battlement(FBuilder& B, double X, double Y, double Height, FColor Wall, FColor Rim)
{
    B.Box({X, Y, Height * 0.5}, {34, 34, Height}, Wall);
    B.Box({X, Y, Height - 1}, {39, 39, 8}, Rim);
    for (const double DX : {-13.0, 13.0})
    {
        for (const double DY : {-13.0, 13.0})
        {
            B.Box({X + DX, Y + DY, Height + 7}, {11, 11, 13}, Wall);
        }
    }
}

void Castle(FBuilder& B)
{
    B.Box({0, 0, 40}, {113, 109, 65}, Stone);
    B.Box({-11, 0, 70}, {73, 67, 45}, Slate);
    B.Box({-11, 0, 92}, {76, 70, 8}, Violet);
    for (const double Y : {-49.0, 49.0})
    {
        Battlement(B, -49, Y, 131, Stone, Slate);
        Battlement(B, 49, Y, 112, Stone, Slate);
        Banner(B, 68, Y, 94, 34, Violet, Gold);
    }
    Door(B, 58, 0, 32, 56, Slate);
    B.Box({63, 0, 8}, {17, 38, 8}, Limestone);
}

void Home(FBuilder& B)
{
    Foundation(B, Limestone);
    B.Box({0, 0, 35}, {124, 127, 56}, Stone);
    B.Box({55, 0, 58}, {40, 64, 13}, Blue);
    Door(B, 64, 0, 37, 44, Limestone);
    for (const double Y : {-45.0, 45.0})
    {
        Banner(B, 63, Y, 57, 33, Blue, Gold);
    }
    B.Add(Cylinder, {-14, 0, 82}, {93, 93, 49}, Limestone);
    B.Add(Cylinder, {-14, 0, 106}, {105, 105, 8}, Azure);
    B.Add(Cone, {-14, 0, 132}, {109, 109, 56}, Blue);
    B.Add(Sphere, {-14, 0, 159}, {15, 15, 16}, Gold);
}

void EnemyKeep(FBuilder& B)
{
    Foundation(B, Ink);
    B.Box({-12, 0, 76}, {120, 125, 141}, Slate);
    B.Box({-12, 0, 143}, {125, 135, 14}, Ink);
    B.Add(Cube, {-22, 0, 156}, {84, 84, 25}, Rust, {0, 45, 0});
    B.Add(Cylinder, {-22, 0, 174}, {47, 47, 18}, Ink);
    B.Add(Cone, {-22, 0, 187}, {40, 40, 27}, Ember);
    for (const double Y : {-51.0, 51.0})
    {
        Battlement(B, 51, Y, 113, Ink, Rust);
        Banner(B, 70, Y, 96, 46, Rust, Ember);
    }
    Door(B, 50, 0, 42, 63, Rust);
}

void Outpost(FBuilder& B)
{
    B.Add(Cylinder, {0, 0, 8}, {100, 100, 16}, Ink);
    B.Add(Cylinder, {0, 0, 71}, {66, 66, 130}, Slate);
    B.Add(Cylinder, {0, 0, 123}, {93, 93, 21}, Ink);
    B.Add(Cylinder, {0, 0, 144}, {65, 65, 30}, Rust);
    B.Add(Cone, {0, 0, 170}, {101, 101, 48}, Ember);
    B.Box({48, 0, 123}, {9, 20, 16}, Rust);
    Banner(B, 37, 0, 116, 50, Rust, Ember);
}

void Resource(FBuilder& B, EEmpireResourceKind Kind, bool bDepleted)
{
    B.Add(Cylinder, {0, 0, 1.5}, {106, 101, 3}, Kind == EEmpireResourceKind::Gold
        ? FColor(96, 94, 89) : FColor(94, 106, 65));
    if (Kind == EEmpireResourceKind::Wood)
    {
        for (const FVector& Tree : {FVector(3, -9, 1), FVector(-24, 19, 0.68), FVector(30, 24, 0.57)})
        {
            const double Height = Tree.Z;
            B.Add(Cylinder, {Tree.X, Tree.Y, 13 * Height}, {19, 19, 26 * Height}, Oak);
            B.Add(Cylinder, {Tree.X, Tree.Y, 25 * Height}, {15, 15, 2}, Straw);
            if (!bDepleted)
            {
                B.Add(Cone, {Tree.X, Tree.Y, 53 * Height}, {61 * Height, 61 * Height, 65 * Height}, Leaf);
                B.Add(Cone, {Tree.X, Tree.Y, 84 * Height}, {48 * Height, 48 * Height, 61 * Height}, Teal);
            }
        }
    }
    else if (Kind == EEmpireResourceKind::Food)
    {
        for (const double Y : {-24.0, 0.0, 24.0})
        {
            const double X = Y == 0 ? -8.0 : 15.0;
            B.Add(Sphere, {X, Y, bDepleted ? 9.0 : 22.0}, {47, 43, bDepleted ? 18.0 : 44.0},
                bDepleted ? FColor(119, 105, 72) : Leaf);
            if (!bDepleted)
            {
                B.Add(Sphere, {X + 4, Y - 6, 41}, {18, 16, 16}, {200, 61, 114});
                B.Add(Sphere, {X + 14, Y + 9, 35}, {15, 15, 14}, {234, 107, 151});
            }
        }
    }
    else
    {
        B.Add(Cube, {-12, -9, 12}, {55, 47, 21}, Slate, {-12, 28, 6});
        B.Add(Cube, {21, 14, 10}, {48, 44, 18}, Stone, {10, -23, 9});
        if (!bDepleted)
        {
            B.Add(Cube, {-12, -11, 31}, {32, 31, 56}, Straw, {-17, 34, 16});
            B.Add(Cube, {16, 12, 26}, {23, 23, 41}, Gold, {13, 21, -19});
            B.Add(Cube, {-10, 22, 21}, {19, 18, 32}, Gold, {21, 34, 12});
        }
    }
}
}

static TAutoConsoleVariable<FString> CVarVisualNation(
    TEXT("Empire.VisualNation"),
    TEXT("France"),
    TEXT("Nation folder under /Game/Units used for authored unit meshes."),
    ECVF_Default);

namespace
{
bool ResolveUnitContent(const FEmpirePieceState& State, FString& Nation, FString& UnitFolder, FString& UnitStem)
{
    if (State.Kind != EEmpirePieceKind::FriendlyUnit)
    {
        return false;
    }
    switch (State.Unit)
    {
    case EEmpireUnitType::Swordsman:
        UnitFolder = TEXT("Swordsman");
        UnitStem = TEXT("swordsman");
        break;
    case EEmpireUnitType::Knight:
        UnitFolder = TEXT("Knight");
        UnitStem = TEXT("knight");
        break;
    default:
        return false;
    }

    // Piece nation from lobby selection; CVar remains a debug override when non-empty and piece has none.
    if (State.Nation != EEmpireNation::None)
    {
        Nation = EmpireGraybox::NationContentFolder(State.Nation);
    }
    else
    {
        Nation = CVarVisualNation.GetValueOnGameThread().TrimStartAndEnd();
        if (Nation.IsEmpty())
        {
            Nation = TEXT("France");
        }
        Nation[0] = FChar::ToUpper(Nation[0]);
        for (int32 Index = 1; Index < Nation.Len(); ++Index)
        {
            Nation[Index] = FChar::ToLower(Nation[Index]);
        }
    }
    return true;
}
}

UStaticMesh* LoadAuthoredUnitMesh(const FEmpirePieceState& State)
{
    FString Nation, UnitFolder, UnitStem;
    if (!ResolveUnitContent(State, Nation, UnitFolder, UnitStem))
    {
        return nullptr;
    }
    const FString Stem = FString::Printf(TEXT("%s_%s"), *Nation.ToLower(), *UnitStem);
    const FSoftObjectPath Path(FString::Printf(
        TEXT("/Game/Units/%s/%s/%s.%s"), *Nation, *UnitFolder, *Stem, *Stem));
    return Cast<UStaticMesh>(Path.TryLoad());
}

USkeletalMesh* LoadAuthoredUnitSkeletalMeshNamed(const FEmpirePieceState& State, const TCHAR* AssetStem)
{
    FString Nation, UnitFolder, UnitStem;
    if (!ResolveUnitContent(State, Nation, UnitFolder, UnitStem))
    {
        return nullptr;
    }
    const FSoftObjectPath Path(FString::Printf(
        TEXT("/Game/Units/%s/%s/%s.%s"), *Nation, *UnitFolder, AssetStem, AssetStem));
    return Cast<USkeletalMesh>(Path.TryLoad());
}

USkeletalMesh* LoadAuthoredUnitSkeletalMesh(const FEmpirePieceState& State)
{
    FString Nation, UnitFolder, UnitStem;
    if (!ResolveUnitContent(State, Nation, UnitFolder, UnitStem))
    {
        return nullptr;
    }
    if (State.Unit == EEmpireUnitType::Knight)
    {
        // Prefer horse root for mounted units; rider is a second component.
        if (USkeletalMesh* Horse = LoadAuthoredUnitSkeletalMeshNamed(
                State, *FString::Printf(TEXT("SK_%s_%s_horse"), *Nation.ToLower(), *UnitStem)))
        {
            return Horse;
        }
    }
    const FString Stem = FString::Printf(TEXT("SK_%s_%s"), *Nation.ToLower(), *UnitStem);
    return LoadAuthoredUnitSkeletalMeshNamed(State, *Stem);
}

UAnimSequence* LoadAuthoredUnitAnimNamed(const FEmpirePieceState& State, const TCHAR* AnimName)
{
    FString Nation, UnitFolder, UnitStem;
    if (!ResolveUnitContent(State, Nation, UnitFolder, UnitStem))
    {
        return nullptr;
    }
    const FSoftObjectPath Path(FString::Printf(
        TEXT("/Game/Units/%s/%s/Anim/%s.%s"), *Nation, *UnitFolder, AnimName, AnimName));
    return Cast<UAnimSequence>(Path.TryLoad());
}

UAnimSequence* LoadAuthoredUnitAnimInFolder(const FEmpirePieceState& State, const TCHAR* SubFolder, const TCHAR* AnimName)
{
    FString Nation, UnitFolder, UnitStem;
    if (!ResolveUnitContent(State, Nation, UnitFolder, UnitStem))
    {
        return nullptr;
    }
    const FSoftObjectPath Path(FString::Printf(
        TEXT("/Game/Units/%s/%s/Anim/%s/%s.%s"), *Nation, *UnitFolder, SubFolder, AnimName, AnimName));
    return Cast<UAnimSequence>(Path.TryLoad());
}

UAnimSequence* LoadAuthoredUnitAnim(const FEmpirePieceState& State, const TCHAR* AnimName)
{
    return LoadAuthoredUnitAnimNamed(State, AnimName);
}

bool IsMountedUnit(const FEmpirePieceState& State)
{
    return State.Kind == EEmpirePieceKind::FriendlyUnit && State.Unit == EEmpireUnitType::Knight;
}

FKit MakeKit(const FEmpirePieceState& State)
{
    FBuilder B;
    switch (State.Kind)
    {
    case EEmpirePieceKind::FriendlyUnit:
    case EEmpirePieceKind::EnemyUnit: Unit(B, State); break;
    case EEmpirePieceKind::Plot: Plot(B, Blue); break;
    case EEmpirePieceKind::Resource: Resource(B, State.Resource, State.ResourceLeft <= 0); break;
    case EEmpirePieceKind::FriendlyBase: Home(B); break;
    case EEmpirePieceKind::EnemyBase: EnemyKeep(B); break;
    case EEmpirePieceKind::Outpost: Outpost(B); break;
    case EEmpirePieceKind::Facility:
        if (State.bConstructing)
        {
            Scaffold(B);
            break;
        }
        Foundation(B);
        switch (State.Facility)
        {
        case EEmpireFacility::Barracks: Barracks(B); break;
        case EEmpireFacility::ArcheryRange: ArcheryRange(B); break;
        case EEmpireFacility::Stable: Stable(B); break;
        case EEmpireFacility::Workshop: Workshop(B); break;
        case EEmpireFacility::Castle: Castle(B); break;
        default: B.Box({0, 0, 36}, {118, 118, 57}, Stone); break;
        }
        break;
    default: break;
    }
    return MoveTemp(B.Parts);
}

void ConfigureVisualMesh(UStaticMeshComponent& Mesh)
{
    Mesh.SetMobility(EComponentMobility::Movable);
    Mesh.bUseDefaultCollision = false;
    Mesh.SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh.SetCollisionResponseToAllChannels(ECR_Ignore);
    Mesh.SetGenerateOverlapEvents(false);
    Mesh.SetCanEverAffectNavigation(false);
}

UMaterialInstanceDynamic* GetPaletteTint(UMaterialInterface& BaseMaterial, FColor Color)
{
    // Share immutable tints across kits instead of creating separate materials for every unit.
    // The mesh components own their references; this cache does not keep dead actors/worlds alive.
    using FKey = TPair<FObjectKey, uint32>;
    static TMap<FKey, TWeakObjectPtr<UMaterialInstanceDynamic>> Paint;
    auto& Cached = Paint.FindOrAdd(FKey(FObjectKey(&BaseMaterial), Color.ToPackedRGBA()));
    UMaterialInstanceDynamic* Tint = Cached.Get();
    if (!Tint)
    {
        Tint = UMaterialInstanceDynamic::Create(&BaseMaterial, GetTransientPackage());
        Tint->SetVectorParameterValue(TEXT("Color"), FLinearColor(Color));
        Cached = Tint;
    }
    return Tint;
}
}
