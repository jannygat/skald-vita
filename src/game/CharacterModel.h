#pragma once

#include <map>
#include <string>
#include <utility>
#include <vector>

#include "core/Assets.h"
#include "core/Image.h"
#include "game/GameData.h"

namespace skald {

// Aspecto de un personaje: colores, peinado y barba (CharacterLooksControl). Los que no son "paper doll"
// (animales, monstruos) son una hoja de imágenes (images/models/<modelPath>) con los mismos colores marcador.
struct CharacterLook {
    bool male = true;
    bool paperDoll = true;     // Character.isPaperDoll
    bool paletteSwap = true;   // Character.paletteSwap
    std::string modelPath;     // hoja del modelo si no es "paper doll"
    bool drawClothing = true;  // Character.drawClothing (datos del personaje)
    std::string skinColor, hairColor, mainColor, secondaryColor, tertiaryColor;  // ids COL_*
    std::string hairModel, beardModel;  // modelPath de hairData/beardData
    std::string baseAnimation = "ANI_BaseAlert";  // Character.setBaseAnimation
    int modelXOffset = 0, modelYOffset = 0;
    std::string portraitId;  // apperanceData.portraitPath (id de portraitData)
};

// Aspecto inicial de un personaje de los datos (Character.applyApperancePack).
CharacterLook makeCharacterLook(const GameData& data, const std::string& characterId);
// El aspecto por defecto (CharacterLooksControl recién creado) de un personaje de los datos, sin paquetes.
CharacterLook defaultCharacterLook(const GameData& data, const CharacterDef& def);
// Character.applyApperancePack: elige al azar peinado, barba, retrato y colores del paquete.
void applyAppearancePack(const GameData& data, CharacterLook& look, const std::string& packId);

// Monta el modelo de un personaje por piezas (Character.getModelTexture, rama isPaperDoll) y lo cachea por
// fotograma. Cada imagen es de 46x46 (16 + 3 x PADDING) con la fila 0 abajo, como el original.
class CharacterModel {
public:
    static constexpr int kPadding = 10;                       // Character.PADDING
    static constexpr int kFrameSize = 16 + kPadding * 3;      // 46
    static constexpr int kXPadding = kPadding * 3 / 2;        // getXPadding() = 15

    // Lo que lleva puesto, ya en rutas de imagen (cada prenda/objeto con su carpeta).
    struct Equipment {
        bool hasClothing = false;
        ClothingDef clothing;  // rutas completas; "" = la parte del cuerpo por defecto
        std::string armor;
        bool hasHeadwear = false, hideHair = false, hideBeard = false;
        std::string headwear;
        bool hasWeapon = false, weaponTwoHanded = false, weaponRanged = false;
        std::string weapon;
        bool hasShield = false;  // solo si está en la mano (no con un arma a dos manos)
        int shieldBackX = 0, shieldBackY = 0;
        std::string shield;
        bool hasLight = false;
        std::string light;
        // Colores del arma y de la armadura (C64Color.getSwapDictionary: SWAP_WEAPON_* y SWAP_ARMOR_*).
        std::string weaponDetailColor, weaponMetalColor, armorDetailColor, armorColor;
    };

    CharacterModel(Assets& assets, const GameData& data, CharacterLook look);
    void setEquipment(Equipment equipment);  // vacía la caché
    int version() const { return version_; }  // cambia con cada setEquipment

    // Fotograma 'frame' de animación. 'overland' = mapa del mundo (añade el estandarte). 'forceWeapon' = con el
    // arma en la mano, como en combate (Character.getFixedTexture, el muñeco de la ficha de inventario).
    // 'combat' = el personaje está en combate (arma en la mano, escudo en el brazo, sin farol).
    const Image* frame(int frame, bool facesRight, bool overland, bool forceWeapon = false, bool combat = false);
    const CharacterLook& look() const { return look_; }

private:
    Image compose(int frame, bool overland, bool forceWeapon, bool combat);
    void paletteSwap(Image& texture) const;
    void layer(Image& target, const FrameOffset* offset, const std::string& path, const std::string& altPath);
    void layer(Image& target, const FrameOffset* offset, const std::string& path);
    void buildSwapTable();

    Assets& assets_;
    const GameData& data_;
    CharacterLook look_;
    Equipment equipment_;
    int version_ = 0;
    std::vector<std::pair<Color32, Color32>> swap_;  // color marcador -> color del aspecto
    std::map<std::tuple<int, bool, bool, bool, bool>, Image> cache_;
};

}  // namespace skald
