#pragma once
#include <string>
namespace wowee::addons {
// Caller supplies a panel name from kPadPanels, never user or chat input.
inline std::string panelBackScript(const std::string& name) {
    return "local n='"+name+"'\n"+R"lua(
local f=rawget(_G,n)
if not f or not f:IsShown() then return end
if n=='LFDDungeonReadyDialog' then
    local leave=rawget(_G,'LFDDungeonReadyDialogLeaveQueueButton')
    if leave and leave:IsShown() and leave:IsEnabled() then leave:Click()
    elseif rawget(_G,'RejectProposal') then RejectProposal() end
    return
end
if n:match('^DropDownList') then CloseDropDownMenus() return end
if n:match('^StaticPopup') then
    local which=f.which
    local info=StaticPopupDialogs and StaticPopupDialogs[which]
    if info and info.noCancelOnEscape then return end
    local cancel=rawget(_G,n..'Button2')
    if cancel and cancel:IsVisible() and cancel:IsEnabled() and CANCEL and cancel:GetText()==CANCEL then
        cancel:Click()
        return
    end
    if info and (f.hideOnEscape or info.hideOnEscape or info.OnCancel) then
        if info.OnCancel then info.OnCancel(f,f.data,'clicked') end
        if f.which==which and f:IsShown() then f:Hide() end
    elseif not info and f.hideOnEscape and StaticPopupSpecial_Hide then
        StaticPopupSpecial_Hide(f)
    end
    return
end
local close=rawget(_G,n..'CloseButton')
if close and close:IsVisible() and close:IsEnabled() then pcall(close.Click,close) end
if f:IsShown() and HideUIPanel then pcall(HideUIPanel,f) end
if f:IsShown() then f:Hide() end
)lua";
}
}
