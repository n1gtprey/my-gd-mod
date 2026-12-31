#include "editor.hpp"
#include "neon.hpp"

#include <Geode/Geode.hpp>
#include <Geode/binding/ButtonSprite.hpp>
#include <Geode/modify/EditorPauseLayer.hpp>
#include <Geode/ui/Popup.hpp>

using namespace geode::prelude;

class AutoDecoPopup : public Popup {
public:
    static AutoDecoPopup* create() {
        auto popup = new AutoDecoPopup();
        if (popup->init()) {
            popup->autorelease();
            return popup;
        }
        delete popup;
        return nullptr;
    }

protected:
    bool init() {
        if (!Popup::init(360.f, 260.f)) return false;
        this->setTitle("Auto Deco");

        auto subtitle = CCLabelBMFont::create("Template: Neon", "goldFont.fnt");
        subtitle->setScale(.5f);
        subtitle->setPosition({180.f, 218.f});
        m_mainLayer->addChild(subtitle);

        this->addColors(190.f);

        this->addOption("Block fill", "block-fill", 40.f, 132.f);
        this->addOption("Patterns", "patterns", 40.f, 102.f);
        this->addOption("Ground glow", "ground-glow", 40.f, 72.f);
        this->addOption("Spike glow", "spike-glow", 196.f, 132.f);
        this->addOption("Black background", "black-background", 196.f, 102.f);

        this->addButton("Decorate", "GJ_button_01.png", 122.f, [this](auto) {
            this->finish(autodeco::decorate({
                option("block-fill"), option("patterns"), option("spike-glow"),
                option("ground-glow"), option("black-background"), colorIndex()
            }));
        });
        this->addButton("Remove", "GJ_button_06.png", 252.f, [this](auto) {
            this->finish(autodeco::removeDecoration());
        });
        return true;
    }

    static bool option(std::string_view key) {
        return Mod::get()->getSavedValue<bool>(key, true);
    }

    static int colorIndex() {
        auto index = Mod::get()->getSavedValue<int64_t>("color-index", 0);
        return static_cast<int>(std::clamp<int64_t>(index, 0, autodeco::kPresets.size() - 1));
    }

    // A row of color squares with a frame around the chosen one.
    void addColors(float y) {
        m_selection = CCSprite::createWithSpriteFrameName("GJ_select_001.png");
        m_selection->setScale(38.f / m_selection->getContentWidth());
        m_mainLayer->addChild(m_selection, 1);

        for (int i = 0; i < static_cast<int>(autodeco::kPresets.size()); ++i) {
            auto color = autodeco::kPresets[i].color;
            auto sprite = CCSprite::createWithSpriteFrameName("GJ_colorBtn_001.png");
            sprite->setColor({color.r, color.g, color.b});
            sprite->setScale(30.f / sprite->getContentWidth());
            auto button = CCMenuItemExt::createSpriteExtra(sprite, [this, i](auto) {
                Mod::get()->setSavedValue<int64_t>("color-index", i);
                this->showColor();
            });
            button->setPosition({49.f + 37.4f * i, y});
            m_buttonMenu->addChild(button);
            m_swatches.push_back(button);
        }

        m_colorName = CCLabelBMFont::create("", "bigFont.fnt");
        m_colorName->setPosition({180.f, y - 28.f});
        m_mainLayer->addChild(m_colorName);
        this->showColor();
    }

    void showColor() {
        int index = colorIndex();
        auto const& preset = autodeco::kPresets[index];
        auto light = autodeco::whiten(preset.color, .35);
        m_selection->setPosition(m_swatches[index]->getPosition());
        m_colorName->setString(fmt::format("Color: {}", preset.name).c_str());
        m_colorName->setColor({light.r, light.g, light.b});
        m_colorName->setScale(.4f);
    }

    void addOption(char const* text, std::string key, float x, float y) {
        auto toggle = CCMenuItemExt::createTogglerWithStandardSprites(.65f, [key](CCMenuItemToggler* t) {
            // Called before the check box changes, so the new value is the opposite.
            Mod::get()->setSavedValue<bool>(key, !t->isToggled());
        });
        toggle->toggle(option(key));
        toggle->setPosition({x, y});
        m_buttonMenu->addChild(toggle);

        auto label = CCLabelBMFont::create(text, "bigFont.fnt");
        label->setAnchorPoint({0.f, .5f});
        label->setScale(.38f);
        label->setPosition({x + 18.f, y});
        m_mainLayer->addChild(label);
    }

    template <class F>
    void addButton(char const* text, char const* background, float x, F callback) {
        auto sprite = ButtonSprite::create(text, "goldFont.fnt", background, .8f);
        auto button = CCMenuItemExt::createSpriteExtra(sprite, std::move(callback));
        button->setPosition({x, 30.f});
        m_buttonMenu->addChild(button);
    }

    void finish(autodeco::Result const& result) {
        FLAlertLayer::create("Auto Deco", result.message, "OK")->show();
        // Closing destroys this popup and its buttons, so it has to come last.
        if (result.ok) this->onClose(nullptr);
    }

    CCSprite* m_selection = nullptr;
    CCLabelBMFont* m_colorName = nullptr;
    std::vector<CCMenuItemSpriteExtra*> m_swatches;
};

class $modify(AutoDecoPauseLayer, EditorPauseLayer) {
    bool init(LevelEditorLayer* editor) {
        if (!EditorPauseLayer::init(editor)) return false;

        // "top-menu" comes from the Node IDs mod. Without it the button gets its own menu.
        auto menu = typeinfo_cast<CCMenu*>(this->getChildByID("top-menu"));
        bool ownMenu = !menu;
        if (ownMenu) {
            auto size = CCDirector::get()->getWinSize();
            menu = CCMenu::create();
            menu->setID("menu"_spr);
            menu->setPosition({size.width / 2, size.height - 28.f});
            this->addChild(menu);
        }

        auto sprite = ButtonSprite::create("Auto Deco", "goldFont.fnt", "GJ_button_02.png", .7f);
        auto button = CCMenuItemExt::createSpriteExtra(sprite, [](auto) {
            AutoDecoPopup::create()->show();
        });
        button->setID("open-button"_spr);
        menu->addChild(button);
        if (!ownMenu) menu->updateLayout();
        return true;
    }
};
