#include <Geode/Geode.hpp>
#include <Geode/modify/PauseLayer.hpp>
#ifdef GEODE_IS_WINDOWS
#include <Geode/modify/CCMouseDispatcher.hpp>
#endif

using namespace geode::prelude;

// Canli sahneyi olcekler (ekran goruntusu degil), boylece ekran cozunurlugunde cizilir.
class ZoomOverlay : public CCLayer {
    Ref<PlayLayer> m_play;
    Ref<CCArray> m_hidden;
    CCPoint m_startPos;
    float m_startScale = 1.f;
    bool m_uiVisible = true;
    GLubyte m_dim = 0;
    CCTouch* m_first = nullptr;
    CCTouch* m_second = nullptr;

    bool init(PlayLayer* play) {
        if (!CCLayer::init()) return false;
        m_play = play;
        m_startPos = play->getPosition();
        m_startScale = play->getScale();

        auto menu = CCMenu::create();
        menu->setPosition({0.f, 0.f});
        menu->setTouchPriority(-1001);
        auto add = [&](char const* text, float x, SEL_MenuHandler fn) {
            auto spr = ButtonSprite::create(text);
            spr->setScale(.6f);
            spr->setOpacity(170);
            auto btn = CCMenuItemSpriteExtra::create(spr, this, fn);
            btn->setPosition({x, 20.f});
            menu->addChild(btn);
        };
        float mid = CCDirector::get()->getWinSize().width / 2;
        add("-", mid - 90, menu_selector(ZoomOverlay::onOut));
        add("+", mid - 45, menu_selector(ZoomOverlay::onIn));
        add("1x", mid + 10, menu_selector(ZoomOverlay::onResetZoom));
        add("Geri", mid + 75, menu_selector(ZoomOverlay::onBack));
        this->addChild(menu);

        this->setTouchEnabled(true);
        return true;
    }

public:
    static inline ZoomOverlay* s_active = nullptr;

    static ZoomOverlay* create(PlayLayer* play) {
        auto ret = new ZoomOverlay();
        if (ret->init(play)) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    // PauseLayer'in kendi butonlarini ve karartmasini gizler
    void open(PauseLayer* pause) {
        m_hidden = CCArray::create();
        for (auto child : CCArrayExt<CCNode*>(pause->getChildren())) {
            if (child->isVisible()) {
                child->setVisible(false);
                m_hidden->addObject(child);
            }
        }
        m_dim = pause->getOpacity();
        pause->setOpacity(0);
        if (m_play->m_uiLayer) {
            m_uiVisible = m_play->m_uiLayer->isVisible();
            m_play->m_uiLayer->setVisible(false);
        }
        pause->addChild(this, 1000);
        s_active = this;
    }

    void restoreGame() {
        m_play->setScale(m_startScale);
        m_play->setPosition(m_startPos);
        if (m_play->m_uiLayer) m_play->m_uiLayer->setVisible(m_uiVisible);
    }

    // Devam / yeniden basla / cikis: hepsinde oyun eski haline doner
    void onExit() override {
        if (s_active == this) {
            s_active = nullptr;
            this->restoreGame();
        }
        m_first = m_second = nullptr;
        CCLayer::onExit();
    }

    void close() {
        auto pause = static_cast<PauseLayer*>(this->getParent());
        for (auto child : CCArrayExt<CCNode*>(m_hidden)) child->setVisible(true);
        pause->setOpacity(m_dim);
        this->removeFromParent();
    }

    void zoomAt(CCPoint focus, float factor) {
        float old = m_play->getScale();
        float next = std::clamp(old * factor, m_startScale, m_startScale * 12.f);
        auto rel = focus - CCDirector::get()->getWinSize() / 2;
        auto offset = m_play->getPosition() - m_startPos;
        m_play->setScale(next);
        this->moveTo(rel - (rel - offset) * (next / old));
    }

    // Ekran disina (bos alana) kaymayi engeller
    void moveTo(CCPoint offset) {
        auto half = CCDirector::get()->getWinSize() / 2;
        float extra = m_play->getScale() / m_startScale - 1.f;
        offset.x = std::clamp(offset.x, -half.width * extra, half.width * extra);
        offset.y = std::clamp(offset.y, -half.height * extra, half.height * extra);
        m_play->setPosition(m_startPos + offset);
    }

    void onIn(CCObject*) { zoomAt(CCDirector::get()->getWinSize() / 2, 1.3f); }
    void onOut(CCObject*) { zoomAt(CCDirector::get()->getWinSize() / 2, 1.f / 1.3f); }
    void onResetZoom(CCObject*) { zoomAt({0.f, 0.f}, 0.f); }
    void onBack(CCObject*) { this->close(); }

    void registerWithTouchDispatcher() override {
        CCDirector::get()->getTouchDispatcher()->addTargetedDelegate(this, -1000, true);
    }

    bool ccTouchBegan(CCTouch* touch, CCEvent*) override {
        // Butonlarin oldugu serit menuye kalsin
        if (touch->getLocation().y < 40.f) return false;
        if (!m_first) m_first = touch;
        else if (!m_second) m_second = touch;
        return true;
    }

    void ccTouchMoved(CCTouch* touch, CCEvent*) override {
        if (touch != m_first && touch != m_second) return;
        if (m_first && m_second) {
            auto other = touch == m_first ? m_second : m_first;
            float before = ccpDistance(touch->getPreviousLocation(), other->getLocation());
            float after = ccpDistance(touch->getLocation(), other->getLocation());
            if (before > 1.f) {
                zoomAt((touch->getLocation() + other->getLocation()) / 2, after / before);
            }
        } else {
            moveTo(m_play->getPosition() - m_startPos + touch->getDelta());
        }
    }

    void ccTouchEnded(CCTouch* touch, CCEvent*) override {
        if (touch == m_first) {
            m_first = m_second;
            m_second = nullptr;
        } else if (touch == m_second) {
            m_second = nullptr;
        }
    }

    void ccTouchCancelled(CCTouch* touch, CCEvent* event) override {
        this->ccTouchEnded(touch, event);
    }
};

class $modify(ZoomPauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();
        auto menu = this->getChildByID("right-button-menu");
        if (!menu) return;
        auto spr = ButtonSprite::create("Zoom");
        spr->setScale(.5f);
        auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(ZoomPauseLayer::onZoom));
        btn->setID("zoom-button"_spr);
        menu->addChild(btn);
        menu->updateLayout();
    }

    void onZoom(CCObject*) {
        auto play = PlayLayer::get();
        if (play && !ZoomOverlay::s_active) ZoomOverlay::create(play)->open(this);
    }

    // ESC / geri tusu once zoom modundan cikar
    void keyBackClicked() {
        if (ZoomOverlay::s_active) ZoomOverlay::s_active->close();
        else PauseLayer::keyBackClicked();
    }
};

#ifdef GEODE_IS_WINDOWS
class $modify(CCMouseDispatcher) {
    bool dispatchScrollMSG(float y, float x) {
        if (ZoomOverlay::s_active) {
            if (y != 0.f) ZoomOverlay::s_active->zoomAt(getMousePos(), y < 0.f ? 1.15f : 1.f / 1.15f);
            return true;
        }
        return CCMouseDispatcher::dispatchScrollMSG(y, x);
    }
};
#endif
