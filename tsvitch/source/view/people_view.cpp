#include "view/people_view.hpp"

#include <borealis/core/application.hpp>
#include <borealis/core/thread.hpp>
#include <borealis/views/image.hpp>
#include <borealis/views/label.hpp>
#include <cpr/cpr.h>
#include <ctime>
#ifdef USE_LIBROMFS
#include <romfs/romfs.hpp>
#endif

#include "api/tsvitch/util/http.hpp"
#include "utils/config_helper.hpp"
#include "utils/file_helper.hpp"
#include "utils/image_helper.hpp"

using nlohmann::json;

static constexpr int COLUMNS            = 4;
static constexpr long long CACHE_SECONDS = 24 * 3600;

PeopleView::PeopleView() {
    this->setAxis(brls::Axis::COLUMN);
    this->registerStringXMLAttribute("url", [this](const std::string& value) { this->url = value; });
    this->registerStringXMLAttribute("cache", [this](const std::string& value) { this->cacheName = value; });
    this->registerStringXMLAttribute("emptyText", [this](const std::string& value) { this->emptyMessage = value; });
    this->registerFilePathXMLAttribute("fallback", [this](const std::string& path) {
#ifdef USE_LIBROMFS
        this->fallback = std::string(romfs::get(path.substr(5)).string());  // without @res/
#else
        tsvitch::readFile(path, this->fallback);
#endif
    });
}

brls::View* PeopleView::create() { return new PeopleView(); }

void PeopleView::onLayout() {
    Box::onLayout();
    if (loaded) return;
    loaded = true;
    // Views cannot be added while the layout is being computed
    std::weak_ptr<bool> token = alive;
    brls::sync([this, token]() {
        if (!token.expired()) this->load();
    });
}

static std::string getText(const json& entry, std::initializer_list<const char*> keys) {
    for (const char* key : keys)
        if (entry.contains(key) && entry[key].is_string() && !entry[key].get_ref<const std::string&>().empty())
            return entry[key].get<std::string>();
    return "";
}

void PeopleView::load() {
    const std::string path    = ProgramConfig::instance().getConfigDir() + "/" + cacheName + ".json";
    std::weak_ptr<bool> token = alive;
    cpr::async([this, token, path, url = this->url, fallback = this->fallback]() {
        std::string text;
        json cache;
        if (tsvitch::readFile(path, text)) cache = json::parse(text, nullptr, false);
        const bool usable = cache.is_object() && cache.contains("data") && cache["data"].is_array() &&
                            cache.contains("fetched_at") && cache["fetched_at"].is_number();
        json people       = usable ? cache["data"] : json::array();

        if (!usable || std::time(nullptr) - cache["fetched_at"].get<long long>() > CACHE_SECONDS) {
            auto response = cpr::Get(cpr::Url{url}, tsvitch::HTTP::HEADERS, tsvitch::HTTP::PROXIES, CPR_SSL,
                                     cpr::Timeout{8000});
            auto fresh    = json::parse(response.text, nullptr, false);
            if (response.status_code == 200 && fresh.is_array()) {
                people = fresh;
                tsvitch::writeFileSafely(path, json{{"fetched_at", (long long)std::time(nullptr)}, {"data", people}}.dump());
            }
        }
        if (people.empty()) {
            auto included = json::parse(fallback, nullptr, false);
            if (included.is_array()) people = included;
        }
        brls::sync([this, token, people]() {
            if (!token.expired()) this->show(people);
        });
    });
}

void PeopleView::showMessage(const std::string& text) {
    auto* label = new brls::Label();
    label->setText(text);
    label->setMarginLeft(20);
    label->setTextColor(brls::Application::getTheme()["font/grey"]);
    this->addView(label);
}

void PeopleView::show(const json& people) {
    brls::Box* row = nullptr;
    int count      = 0;
    for (const auto& person : people) {
        if (!person.is_object()) continue;
        const std::string name = getText(person, {"name", "login"});
        if (name.empty() || name.find("[bot]") != std::string::npos) continue;

        if (count++ % COLUMNS == 0) {
            row = new brls::Box(brls::Axis::ROW);
            row->setMarginBottom(20);
            this->addView(row);
        }
        auto* card = new brls::Box(brls::Axis::COLUMN);
        card->setWidthPercentage(100.0f / COLUMNS);
        card->setAlignItems(brls::AlignItems::CENTER);

        auto* image = new brls::Image();
        image->setWidth(64);
        image->setHeight(64);
        image->setCornerRadius(32);
        image->setImageFromRes("pictures/default_avatar.png");
        const std::string avatar = getText(person, {"avatar", "avatar_url"});
        if (avatar.rfind("http", 0) == 0) ImageHelper::with(image)->load(avatar);
        card->addView(image);

        auto* label = new brls::Label();
        label->setText(name);
        label->setSingleLine(true);
        label->setFontSize(15);
        label->setMarginTop(8);
        label->setMaxWidth(150);
        card->addView(label);
        row->addView(card);
    }
    if (!count) showMessage(emptyMessage);
}
