#include "game/CharacterModel.h"

#include "core/Profile.h"

#include <algorithm>
#include <optional>

#include "core/Random.h"

namespace skald {

namespace {

constexpr const char* kBodies = "images/models/bodies/";

// TextParser.processStringFromOrList: un elemento al azar de la lista ("" si está vacía).
std::string pickFrom(const std::vector<std::string>& list) {
    if (list.empty()) return "";
    return list[visualRandom().range(0, static_cast<int>(list.size()))];
}

// CharacterLooksControl.testIfListContains: el color si está permitido; si no, el primero de la lista.
std::string allowedColor(const std::string& value, const std::vector<std::string>& list) {
    if (list.empty()) return "";
    for (const std::string& item : list) {
        if (Assets::normalize(item) == Assets::normalize(value)) return value;
    }
    return list[0];
}

}  // namespace

CharacterLook defaultCharacterLook(const GameData& data, const CharacterDef& def) {
    CharacterLook look;
    look.male = def.male;
    look.paperDoll = def.paperDoll;
    look.paletteSwap = def.paletteSwap;
    look.modelPath = def.modelPath;
    look.drawClothing = def.drawClothing;
    look.modelXOffset = def.modelXOffset;
    look.modelYOffset = def.modelYOffset;
    // Colores por defecto (constructor de CharacterLooksControl).
    auto first = [&](const char* list) {
        const auto& ids = data.colorIds(list);
        return ids.empty() ? std::string() : ids[0];
    };
    look.skinColor = first("skin");
    look.hairColor = first("hair");
    look.mainColor = look.secondaryColor = look.tertiaryColor = first("clothing");
    return look;
}

CharacterLook makeCharacterLook(const GameData& data, const std::string& characterId) {
    const CharacterDef* def = data.character(characterId);
    if (!def) return CharacterLook();
    CharacterLook look = defaultCharacterLook(data, *def);
    for (const std::string& packId : def->appearancePacks) applyAppearancePack(data, look, packId);
    return look;
}

void applyAppearancePack(const GameData& data, CharacterLook& look, const std::string& packId) {
    {
        const AppearanceDef* app = data.appearance(packId);
        if (!app) return;
        if (look.male) {
            if (!app->idleAnim.empty()) look.baseAnimation = app->idleAnim;
        } else if (!app->femaleIdleAnim.empty()) {
            look.baseAnimation = app->femaleIdleAnim;
        } else if (!app->idleAnim.empty()) {
            look.baseAnimation = app->idleAnim;
        }
        if (look.drawClothing) {
            if (look.male) {
                const std::string hair = pickFrom(app->hairStyles);
                if (!hair.empty()) look.hairModel = data.hairModel(hair);
                const std::string beard = pickFrom(app->beardStyles);
                if (!beard.empty()) look.beardModel = data.beardModel(beard);
            } else {
                std::string hair = pickFrom(app->femaleHairStyles);
                if (hair.empty()) hair = pickFrom(app->hairStyles);
                if (!hair.empty()) look.hairModel = data.hairModel(hair);
            }
        }
        if (!app->portraitPath.empty()) look.portraitId = app->portraitPath;
        if (look.paletteSwap) {
            std::string c = pickFrom(app->mainColors);
            if (!c.empty()) look.mainColor = allowedColor(c, data.colorIds("clothing"));
            c = pickFrom(app->secColors);
            if (!c.empty()) look.secondaryColor = allowedColor(c, data.colorIds("clothing"));
            c = pickFrom(app->tertiaryColors);
            if (!c.empty()) look.tertiaryColor = allowedColor(c, data.colorIds("clothing"));
            c = pickFrom(app->skinColors);
            if (!c.empty()) look.skinColor = allowedColor(c, data.colorIds("skinAll"));
            c = pickFrom(app->hairColors);
            if (!c.empty()) look.hairColor = allowedColor(c, data.colorIds("hair"));
        }
    }
}

CharacterModel::CharacterModel(Assets& assets, const GameData& data, CharacterLook look)
    : assets_(assets), data_(data), look_(std::move(look)) {
    buildSwapTable();
}

void CharacterModel::setEquipment(Equipment equipment) {
    equipment_ = std::move(equipment);
    cache_.clear();
    ++version_;
    swap_.clear();
    buildSwapTable();
}

void CharacterModel::buildSwapTable() {
    if (!look_.paletteSwap) return;
    // C64Color.getSwapDictionary: cada marcador (y su sombra) pasa al color del aspecto (y su sombra).
    auto add = [&](const char* marker, const std::string& colorId) {
        if (colorId.empty()) return;
        const ColorDef* color = data_.color(colorId);
        Color32 key, keyShade;
        if (!color || !data_.markerColor(marker, key) || !data_.markerColor(std::string(marker) + "_SHADE", keyShade)) {
            return;
        }
        const ColorDef* shade = data_.color(color->shade);
        swap_.emplace_back(key, color->color);
        swap_.emplace_back(keyShade, shade ? shade->color : color->color);
    };
    add("SWAP_SKIN", look_.skinColor);
    add("SWAP_HAIR", look_.hairColor);
    add("SWAP_MAIN", look_.mainColor);
    add("SWAP_SECONDARY", look_.secondaryColor);
    add("SWAP_TERTIARY", look_.tertiaryColor);
    add("SWAP_WEAPON_DETAIL", equipment_.weaponDetailColor);
    add("SWAP_WEAPON_COLOR", equipment_.weaponMetalColor);
    add("SWAP_ARMOR_DETAIL", equipment_.armorDetailColor);
    add("SWAP_ARMOR_COLOR", equipment_.armorColor);
}

const Image* CharacterModel::frame(int frame, bool facesRight, bool overland, bool forceWeapon, bool combat) {
    const auto key = std::make_tuple(frame, facesRight, overland, forceWeapon, combat);
    auto it = cache_.find(key);
    if (it != cache_.end()) return &it->second;
    prof::Scope profile(prof::Model);
    Image image = compose(frame, overland, forceWeapon, combat);
    if (!facesRight) image.flipHorizontally();  // !spriteFacesRight()
    return &cache_.emplace(key, std::move(image)).first->second;
}

void CharacterModel::layer(Image& target, const FrameOffset* offset, const std::string& path, const std::string& altPath) {
    // Character.applyModelLayer con ruta alternativa (no tiene en cuenta 'flipped' si la ruta principal existe).
    if (!offset) return;
    const Image* image = path.empty() ? nullptr : assets_.subImage(path, offset->frame);
    if (image) image->drawOnto(target, kXPadding + offset->x, offset->y);
    else if (!altPath.empty()) layer(target, offset, altPath);
}

void CharacterModel::layer(Image& target, const FrameOffset* offset, const std::string& path) {
    if (!offset || path.empty()) return;
    const Image* image = assets_.subImage(path, offset->frame);
    if (!image) return;
    if (offset->flipped) {
        Image flipped = *image;
        flipped.flipHorizontally();
        flipped.drawOnto(target, kXPadding + offset->x, offset->y);
    } else {
        image->drawOnto(target, kXPadding + offset->x, offset->y);
    }
}

void CharacterModel::paletteSwap(Image& texture) const {
    // TextureData.paletteSwap: sustituye los colores marcador exactos.
    if (swap_.empty()) return;
    // Casi todo el fotograma es transparente: esos píxeles solo pueden cambiar si algún marcador lo es.
    bool transparentMarker = false;
    for (const auto& entry : swap_) transparentMarker = transparentMarker || entry.first.a == 0;
    Color32* p = texture.data();
    for (int i = 0, n = texture.width() * texture.height(); i < n; ++i) {
        if (p[i].a == 0 && !transparentMarker) continue;
        for (const auto& [from, to] : swap_) {
            if (p[i].r == from.r && p[i].g == from.g && p[i].b == from.b && p[i].a == from.a) {
                p[i] = to;
                break;
            }
        }
    }
}

Image CharacterModel::compose(int frame, bool overland, bool forceWeapon, bool combat) {
    if (!look_.paperDoll) {
        // Character.getModelTexture, rama !isPaperDoll(): el fotograma de la hoja con PADDING px a los lados y
        // arriba (la imagen va abajo del todo).
        const Image* sub = look_.modelPath.empty() ? nullptr : assets_.subImage("images/models/" + look_.modelPath, frame);
        if (!sub) return Image(16 + kPadding * 2, 16 + kPadding * 2);
        Image texture(sub->width() + kPadding * 2, sub->height() + kPadding * 2);
        sub->drawOnto(texture, kPadding, 0);
        paletteSwap(texture);
        return texture;
    }
    // Character.getModelTexture, rama isPaperDoll(), fuera de combate (las poses de ataque llegarán con él).
    const ModelOffsets& o = data_.modelOffsets();
    auto at = [frame](const OffsetTable& table) { return ModelOffsets::find(table, frame); };
    Image texture(kFrameSize, kFrameSize);
    const Equipment& e = equipment_;
    const bool clothing = look_.drawClothing && e.hasClothing;
    // En combate el arma va en la mano, el escudo en el brazo y el farol no se dibuja (isInCombat).
    const bool weaponInHand = forceWeapon || combat;
    const bool light = e.hasLight && !combat;

    const std::string defaultLegs = std::string(kBodies) + "legs/legs";
    const std::string defaultTorso = std::string(kBodies) + (look_.male ? "torsos/torso" : "torsos/torsofemale");
    const std::string defaultArms = std::string(kBodies) + "arms/arms";
    // Un objeto colgado del torso: fotograma 5 de su hoja, desplazado respecto al torso.
    auto onTorso = [&](int dx, int dy) -> std::optional<FrameOffset> {
        const FrameOffset* torso = at(o.torso);
        if (!torso) return std::nullopt;
        FrameOffset offset{torso->x + dx, torso->y + dy, 5, torso->rotateLeft, torso->flipped};
        return offset;
    };

    // Arma a dos manos o de distancia: a la espalda.
    if (e.hasWeapon && !weaponInHand && (e.weaponTwoHanded || e.weaponRanged)) {
        if (auto offset = onTorso(-5 + (e.weaponRanged ? 2 : 0), -3 - (e.weaponRanged ? 2 : 0))) layer(texture, &*offset, e.weapon);
    }
    // Escudo a la espalda si se lleva una luz (o si la animación no tiene posición para el escudo).
    if (e.hasShield && (light || !at(o.shield))) {
        if (auto offset = onTorso(1 + e.shieldBackX, e.shieldBackY)) layer(texture, &*offset, e.shield);
    }
    if (clothing) {
        if (!e.clothing.cloak.empty()) layer(texture, at(o.cloak), e.clothing.cloak);
        layer(texture, at(o.legs), e.clothing.legs, defaultLegs);
        layer(texture, at(o.torso), e.clothing.torso, defaultTorso);
    } else {
        layer(texture, at(o.legs), defaultLegs);
        layer(texture, at(o.torso), defaultTorso);
    }
    if (!e.armor.empty()) layer(texture, at(o.torso), e.armor);
    layer(texture, at(o.head), std::string(kBodies) + "heads/head");
    if (look_.drawClothing && e.hasHeadwear) layer(texture, at(o.head), e.headwear);
    if (look_.male && (!e.hasHeadwear || !e.hideBeard) && !look_.beardModel.empty()) {
        if (const FrameOffset* head = at(o.head)) {
            FrameOffset beard = *head;  // la barba va un píxel más abajo y usa el fotograma de animación
            beard.y -= 1;
            beard.frame = frame;
            layer(texture, &beard, "images/models/beard/" + look_.beardModel);
        }
    }
    if ((!e.hasHeadwear || !e.hideHair) && !look_.hairModel.empty()) layer(texture, at(o.head), "images/models/hair/" + look_.hairModel);
    // Arma de una mano: a la cintura.
    if (e.hasWeapon && !weaponInHand && !e.weaponTwoHanded) {
        if (auto offset = onTorso(-5 - 2, -3 - 10)) layer(texture, &*offset, e.weapon);
    }
    if (clothing) layer(texture, at(o.arms), e.clothing.arms, defaultArms);
    else layer(texture, at(o.arms), defaultArms);
    if (e.hasShield && !light) layer(texture, at(o.shield), e.shield);
    if (light) layer(texture, at(o.light), e.light);
    if (overland && !forceWeapon) {  // drawOverlandItem: el estandarte en el mapa del mundo
        layer(texture, at(o.banner), "images/models/items/banner");
        layer(texture, at(o.weapon), "images/models/items/banner");
    } else if (e.hasWeapon && weaponInHand) {  // el arma en la mano, con su "estela"
        layer(texture, at(o.swoosh), "images/models/items/swoosh");
        layer(texture, at(o.weapon), e.weapon);
    }

    paletteSwap(texture);
    if (const FrameOffset* global = at(o.global)) {
        if (global->rotateLeft) {
            // TextureData.rotateTextureLeft (el muerto queda tumbado): (x, y) pasa a (alto - 1 - y, x).
            Image rotated(texture.height(), texture.width());
            for (int x = 0; x < texture.width(); ++x) {
                for (int y = 0; y < texture.height(); ++y) rotated.at(texture.height() - 1 - y, x) = texture.at(x, y);
            }
            texture = std::move(rotated);
        }
        if (global->flipped) texture.flipHorizontally();
    }
    return texture;
}

}  // namespace skald
