// Small helpers for the pages of the menus: they add parts to a page, and write texts that all pages share.
//
//   using namespace h3::native::menu_pages;

#pragma once

#include "objects/call_helpers.h"

#include <cstdint>

PPC_EXTERN_FUNC(sub_82089550);  // user_interface_shared_globals_get
PPC_EXTERN_FUNC(sub_821BFA40);  // text_list_read
PPC_EXTERN_FUNC(sub_82486F08);  // screen_add_fill_in
PPC_EXTERN_FUNC(sub_82484E90);  // menu_memory_allocate
PPC_EXTERN_FUNC(sub_82484F88);  // menu_memory_free
PPC_EXTERN_FUNC(sub_82486578);  // screen_get_window
PPC_EXTERN_FUNC(sub_82483310);  // question_request_construct
PPC_EXTERN_FUNC(sub_82482B68);  // menu_message_post
PPC_EXTERN_FUNC(sub_82489840);  // widget_set_visible
PPC_EXTERN_FUNC(sub_8248BFA0);  // widget_find_child

namespace h3::native::menu_pages
{
    // Shows a part of a page, or hides it (isShown: 1 or 0). Nothing happens if there is no such part.
    //   kind, name: see interface/widget_kinds.h and types/menu_names.h
    inline void ShowPart(PPCContext& ctx, uint8_t* base, uint32_t page, uint32_t kind, uint32_t name, uint32_t isShown)
    {
        const uint32_t part = Call(ctx, base, sub_8248BFA0, page, kind, name);
        if (part != 0)
            Call(ctx, base, sub_82489840, part, isShown);
    }

    // A text on a page can contain a word in angle brackets, such as "<players>", that is replaced while the page is seen.
    // This adds the part that does so. word: the address of the word; giveText: the function that writes the text for it.
    // Without memory for the part the word stays as it is
    inline uint32_t AddFillIn(PPCContext& ctx, uint8_t* base, uint32_t page, uint32_t word, uint32_t giveText)
    {
        using namespace objects::call_helpers;
        constexpr uint32_t kFunctions = 0x8204E7D8, kBytes = 20;
        const uint32_t part = Call(ctx, base, sub_82484E90, kBytes);
        if (part != 0)
        {
            Store32(part, kFunctions);
            Store32(part + 4, word);
            Store16(part + 8, 0);
            Store32(part + 12, page);
            Store32(part + 16, giveText);
        }
        return Call(ctx, base, sub_82486F08, page, part);
    }

    // Finds one of a page's lists by its name: {.., +404 the lists, .., +532 how many}; a list: {.., +4 its name}. 0 if there is none
    inline uint32_t FindList(uint32_t page, uint32_t name)
    {
        using objects::Load32;
        const int32_t count = int32_t(Load32(page + 532));
        for (int32_t i = 0; i < count; ++i)
        {
            const uint32_t list = Load32(page + 404 + uint32_t(i) * 4);
            if (Load32(list + 4) == name)
                return list;
        }
        return 0;
    }

    // Gives a list with lines to its page: {.., +404 its lists, .., +532 how many}. A list that couldn't be set up is destroyed.
    // isMade: what the function gave back that sets up the list
    inline uint32_t KeepList(PPCContext& ctx, uint8_t* base, uint32_t page, uint32_t list, uint32_t isMade)
    {
        using namespace objects::call_helpers;
        constexpr uint32_t kLists = 404, kCount = 532;
        if (True(isMade))
        {
            const uint32_t count = objects::Load32(page + kCount);
            Store32(page + kLists + count * 4, list);
            Store32(page + kCount, objects::Load32(page + kCount) + 1);
            return isMade;
        }
        CallMethod(ctx, base, list, 0, 0u);
        return Call(ctx, base, sub_82484F88, list);
    }

    // Writes one of the texts that all pages share, by its name. If there are none, the text stays empty
    inline void WriteSharedText(PPCContext& ctx, uint8_t* base, uint32_t textAt, uint32_t name)
    {
        using namespace objects::call_helpers;
        Store16(textAt, 0);
        const uint32_t globals = Call(ctx, base, sub_82089550);
        const uint32_t texts = globals != 0 ? objects::Load32(globals + 28) : kNone;
        if (texts != kNone)
            Call(ctx, base, sub_821BFA40, texts, name, textAt);
    }

    // Copies a text with its end, but at most so many letters (2 bytes each), the end among them
    inline void CopyText(uint32_t to, uint32_t from, uint32_t letters)
    {
        using namespace objects::call_helpers;
        for (uint32_t i = 0; int32_t(i) < int32_t(letters); ++i)
        {
            const uint32_t letter = objects::Load16(from + i * 2);
            Store16(to + i * 2, letter);
            if (letter == 0)
                break;
        }
        Store16(to + letters * 2 - 2, 0);
    }

    // Asks a user something on a small page of its own, such as "Leave the game?". The answer comes back to the page as an event.
    // question: its name (questions:: in types/menu_names.h). belongsToPage: the question becomes a part of the page, and closes with it.
    // Out: whether the question is open now; without memory it isn't
    inline bool AskQuestion(PPCContext& ctx, uint8_t* base, uint32_t page, uint32_t user, uint32_t question, bool belongsToPage)
    {
        using namespace objects::call_helpers;
        constexpr uint32_t kBytes = 76;
        const uint32_t memory = Call(ctx, base, sub_82484E90, kBytes);
        if (memory == 0)
            return false;
        // {.., +64 its name, .., +200 its number}
        const uint32_t pageName = objects::Load32(page + 64), window = Call(ctx, base, sub_82486578, page);
        const uint32_t request = Call(ctx, base, sub_82483310, memory, user, window, pageName, question, pageName);
        if (request == 0)
            return false;
        if (belongsToPage)
            Store32(request + 48, objects::Load32(page + 200));
        Call(ctx, base, sub_82482B68, request);
        return true;
    }
}
