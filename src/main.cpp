#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>

using namespace geode::prelude;

class $modify(MyMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;

        auto menu = this->getChildByID("bottom-menu");
        if (!menu) return true;

        auto button = CCMenuItemSpriteExtra::create(
            CCSprite::createWithSpriteFrameName("GJ_likeBtn_001.png"),
            this,
            menu_selector(MyMenuLayer::onMyButton)
        );
        button->setID("hello-button"_spr);

        menu->addChild(button);
        menu->updateLayout();
        return true;
    }

    void onMyButton(CCObject*) {
        FLAlertLayer::create("My GD Mod", "The mod works!", "OK")->show();
    }
};
