#include "editor.hpp"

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
        if (!Popup::init(280.f, 220.f)) return false;
        this->setTitle("Auto Deco");

        auto subtitle = CCLabelBMFont::create("Template: Neon", "bigFont.fnt");
        subtitle->setScale(.45f);
        subtitle->setColor({0, 220, 255});
        subtitle->setPosition({140.f, 176.f});
        m_mainLayer->addChild(subtitle);

        this->addOption("Dark fill", "dark-fill", 142.f);
        this->addOption("Spike glow", "spike-glow", 110.f);
        this->addOption("Dark background", "dark-background", 78.f);

        this->addButton("Decorate", "GJ_button_01.png", 92.f, [this](auto) {
            this->finish(autodeco::decorate({
                option("dark-fill"), option("spike-glow"), option("dark-background")
            }));
        });
        this->addButton("Remove", "GJ_button_06.png", 200.f, [this](auto) {
            this->finish(autodeco::removeDecoration());
        });
        return true;
    }

    static bool option(std::string_view key) {
        return Mod::get()->getSavedValue<bool>(key, true);
    }

    void addOption(char const* text, std::string key, float y) {
        auto toggle = CCMenuItemExt::createTogglerWithStandardSprites(.7f, [key](CCMenuItemToggler* t) {
            // Called before the check box changes, so the new value is the opposite.
            Mod::get()->setSavedValue<bool>(key, !t->isToggled());
        });
        toggle->toggle(option(key));
        toggle->setPosition({60.f, y});
        m_buttonMenu->addChild(toggle);

        auto label = CCLabelBMFont::create(text, "bigFont.fnt");
        label->setAnchorPoint({0.f, .5f});
        label->setScale(.45f);
        label->setPosition({82.f, y});
        m_mainLayer->addChild(label);
    }

    template <class F>
    void addButton(char const* text, char const* background, float x, F callback) {
        auto sprite = ButtonSprite::create(text, "goldFont.fnt", background, .8f);
        auto button = CCMenuItemExt::createSpriteExtra(sprite, std::move(callback));
        button->setPosition({x, 32.f});
        m_buttonMenu->addChild(button);
    }

    void finish(autodeco::Result const& result) {
        FLAlertLayer::create("Auto Deco", result.message, "OK")->show();
        // Closing destroys this popup and its buttons, so it has to come last.
        if (result.ok) this->onClose(nullptr);
    }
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
