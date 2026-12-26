#pragma once

#include <functional>

#include "view/recycling_grid.hpp"
#include "view/video_card.hpp"

// Grid of channel cards; the grid must register RecyclingGridItemLiveVideoCard as "Cell"
class ChannelDataSource : public RecyclingGridDataSource {
public:
    using OnSelected = std::function<void(const tsvitch::LiveM3u8ListResult& channels, size_t index)>;

    ChannelDataSource(tsvitch::LiveM3u8ListResult channels, OnSelected onSelected)
        : channels(std::move(channels)), onSelected(std::move(onSelected)) {}

    RecyclingGridItem* cellForRow(RecyclingGrid* recycler, size_t index) override {
        auto* item = (RecyclingGridItemLiveVideoCard*)recycler->dequeueReusableCell("Cell");
        item->setChannel(channels[index]);
        return item;
    }

    size_t getItemCount() override { return channels.size(); }

    void onItemSelected(RecyclingGrid*, size_t index) override {
        if (index < channels.size()) onSelected(channels, index);
    }

    void clearData() override { channels.clear(); }

private:
    tsvitch::LiveM3u8ListResult channels;
    OnSelected onSelected;
};
