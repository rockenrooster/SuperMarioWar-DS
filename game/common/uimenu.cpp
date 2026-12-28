#include "uimenu.h"

#include "GameValues.h" // UI_Menu::SendInput
#include "ResourceManager.h"
#include "input.h"
#include "plat/Draw.hpp"
#include "plat/Pads.hpp"
#include "uicontrol.h"

#include <cassert>

extern short LookupTeamID(short id);

extern CGameValues game_values;
extern CResourceManager* rm;


//The console of a human player, as in CPlayerInput::Update; -1: the computer's
static int ConsoleOf(int iPlayer)
{
    if (game_values.playercontrol[iPlayer] != 1)
        return -1;
    int iHumans = 0;
    for (int i = 0; i < iPlayer; i++)
        iHumans += game_values.playercontrol[i] == 1;
    return iHumans % plat::consoles;
}

bool ui_here(int iPlayer) { return plat::linked ? ConsoleOf(iPlayer) == plat::thisConsole : ConsoleOf(iPlayer) >= 0; }

std::string ui_who(int iPlayer)
{
    const int iConsole = ConsoleOf(iPlayer);
    if (!plat::linked || iConsole < 0)
        return "Player " + std::to_string(iPlayer + 1);
    return iConsole == plat::thisConsole ? "You" : plat::otherName;
}

std::string ui_whoseTurn(int iTeam, const char* szDoes)
{
    if (iTeam < 0)
        return {};
    int iHere = 0, iChooser = -1;
    for (int i = 0; i < MAX_PLAYERS; i++)
        iHere += ui_here(i);
    for (int i = 0; i < game_values.teamcounts[iTeam]; i++) {
        const int iPlayer = game_values.teamids[iTeam][i];
        if (ui_here(iPlayer))
            return iHere > 1 ? "Player " + std::to_string(iPlayer + 1) + " " + szDoes : "";
        if (ConsoleOf(iPlayer) >= 0)
            iChooser = iPlayer;
    }
    return (iChooser < 0 ? "The computer" : ui_who(iChooser)) + " " + szDoes + "...";
}

void UI_Menu::AddControl(UI_Control* control, UI_Control* up, UI_Control* down, UI_Control* left, UI_Control* right)
{
    control->setParent(this);
    control->setNeighbor(MenuNavDirection::Up, up);
    control->setNeighbor(MenuNavDirection::Down, down);
    control->setNeighbor(MenuNavDirection::Left, left);
    control->setNeighbor(MenuNavDirection::Right, right);
    controls.emplace_back(control);
}

void UI_Menu::AddNonControl(UI_Control* control)
{
    control->setParent(this);
    controls.emplace_back(control);
}

void UI_Menu::setInitialFocus(UI_Control* control)
{
    m_initialFocus = control;
    ResetMenu();
}

void UI_Menu::ResetMenu()
{
    if (m_currentFocus) {
        m_currentFocus->Modify(false);
        m_currentFocus->Select(false);
    }

    m_currentFocus = m_initialFocus;
    m_part = 0;

    if (m_currentFocus)
        fModifyingItem = m_currentFocus->Select(true);

    eyeCandy.clean();
}

void UI_Menu::Update()
{
    for (const std::unique_ptr<UI_Control>& control : controls) {
        control->Update();
    }

    eyeCandy.cleanDeadObjects();
    eyeCandy.update();
}

bool UI_Menu::FillsTop() const
{
    for (const std::unique_ptr<UI_Control>& control : controls) {
        if (control->IsOnTop() && control->FillsTop() && control->IsVisible())
            return true;
    }
    return false;
}

void UI_Menu::Draw()
{
    //DS port: buttons and fields are on the lower screen
    bool fDrawn = false;
    for (const std::unique_ptr<UI_Control>& control : controls) {
        if (control->IsOnTop() && control->IsVisible()) {
            control->Draw();
            fDrawn = true;
        }
    }

    if (!fDrawn)
        DrawFocus();

    eyeCandy.draw();
}

//The logo, and in large letters what is selected
void UI_Menu::DrawFocus()
{
    rm->menu_smw.draw(320 - rm->menu_smw.getWidth() / 2, 45);

    m_cells.clear();
    Cells(m_cells);
    for (const UI_Cell& cell : m_cells) {
        if (!cell.selected)
            continue;
        plat::drawFill({40, 260, 560, 130}, 0x181818, 170);
        if (cell.kind == UI_Cell::Button) {
            rm->menu_font_large.drawCentered(320, 290, cell.label);
        } else {
            rm->menu_font_small.drawCentered(320, 272, cell.label);
            const std::string value = cell.level >= 0 && cell.value.empty() ? std::to_string(cell.level) : cell.value;
            const gfxFont& font = rm->menu_font_large.getWidth(value) < 540 ? rm->menu_font_large : rm->menu_font_small;
            font.drawCentered(320, 318, value);
        }
        break;
    }
}

void UI_Menu::Cells(std::vector<UI_Cell>& cells)
{
    const size_t first = cells.size();
    for (const std::unique_ptr<UI_Control>& control : controls) {
        if (!control->IsVisible())
            continue;
        if (m_dialog[0]) {
            if (control.get() != m_dialog[0] && control.get() != m_dialog[1])
                continue;
        } else if (m_currentFocus && m_currentFocus->IsAutoModify() && control.get() != m_currentFocus) {
            continue;  //it has the page for itself
        }
        const size_t own = cells.size();
        control->Cells(cells);
        if (control->IsJoined() && own > first && cells.size() > own && cells[own - 1].kind == UI_Cell::Button)
            cells[own].joined = true;
        for (size_t i = own; i < cells.size(); i++) {
            if (!cells[i].control) {
                cells[i].control = control.get();
                cells[i].selected = control.get() == m_currentFocus && (cells[i].part == m_part || cells.size() == own + 1);
            }
            if (m_dialog[1] && control.get() == m_dialog[1])
                cells[i].joined = true;
        }
    }
    if (cells.size() > first)
        cells[first].joined = false;
}

std::string UI_Menu::Title() const
{
    if (m_dialog[0])
        return m_dialogTitle;
    if (!m_title.empty())
        return m_title;
    if (m_currentFocus && m_currentFocus->IsAutoModify() && m_currentFocus->Title())
        return *m_currentFocus->Title();
    for (const std::unique_ptr<UI_Control>& control : controls) {
        const std::string* title = control->IsVisible() ? control->Title() : nullptr;
        if (title && !title->empty()) {
            const std::string end = " Menu";
            if (title->size() > end.size() && title->compare(title->size() - end.size(), end.size(), end) == 0)
                return title->substr(0, title->size() - end.size());
            return *title;
        }
    }
    return plat::PHONE ? "Super Mario War" : "Super Mario War DS";
}

const char* UI_Menu::Hint() const
{
    if (m_dialog[0])
        return nullptr;
    static std::string turn;
    turn = ui_whoseTurn(iControllingTeam);
    if (!turn.empty())
        return turn.c_str();
    return m_currentFocus ? m_currentFocus->Hint() : nullptr;
}

void UI_Menu::BeginDialog(std::string title, UI_Control* yes, UI_Control* no)
{
    m_dialogTitle = std::move(title);
    m_dialog[0] = yes;
    m_dialog[1] = no;
}

void UI_Menu::EndDialog()
{
    m_dialog[0] = m_dialog[1] = nullptr;
}

void UI_Menu::Focus(UI_Control* control, short part)
{
    m_part = part;
    if (control == m_currentFocus)
        return;
    if (m_currentFocus)
        m_currentFocus->Select(false);
    m_currentFocus = control;
    fModifyingItem = control->Select(true);
}

//What a control answers when it is chosen or changed
MenuCodeEnum UI_Menu::Chosen(MenuCodeEnum code)
{
    if (code == MENU_CODE_MODIFY_ACCEPTED || code == MENU_CODE_UNSELECT_ITEM) {
        fModifyingItem = code == MENU_CODE_MODIFY_ACCEPTED;
        return MENU_CODE_NONE;
    }
    return code;
}

MenuCodeEnum UI_Menu::Tapped(unsigned number, unsigned action)
{
    if (action == CPlayerInput::TAP_BACK) {
        if (!fModifyingItem)
            return cancelCode;
        fModifyingItem = false;  //a button was to be pressed for this field
        m_currentFocus->Modify(false);
        return MENU_CODE_NONE;
    }
    m_cells.clear();
    Cells(m_cells);
    if (number >= m_cells.size() || !m_cells[number].control || m_cells[number].kind == UI_Cell::Info)
        return MENU_CODE_NONE;
    const UI_Cell cell = m_cells[number];
    if (fModifyingItem) {
        m_currentFocus->Modify(false);
        fModifyingItem = false;
    }
    Focus(cell.control, cell.part);
    if (action == CPlayerInput::TAP_LEFT || action == CPlayerInput::TAP_RIGHT)
        return Chosen(cell.control->Step(cell.part, action == CPlayerInput::TAP_LEFT ? -1 : 1, false));
    if (action == CPlayerInput::TAP_CELL && cell.level < 0)
        return Chosen(cell.control->Press(cell.part));
    return MENU_CODE_NONE;
}

MenuCodeEnum UI_Menu::SendInput(CPlayerInput* playerInput)
{
    for (const CPlayerInput::Tap& tap : playerInput->taps) {
        // Only allow the controlling team to control the menu (if there is one)
        if (tap.fPressed && (iControllingTeam == -1 || (tap.iPlayer >= 0 && iControllingTeam == LookupTeamID(tap.iPlayer)) || (fAllowExitButton && tap.iAction == CPlayerInput::TAP_BACK))
            && !(m_currentFocus && m_currentFocus->IsAutoModify()))
            return Tapped(tap.iCell, tap.iAction);
    }

    if (fModifyingItem) {
        MenuCodeEnum ret = m_currentFocus->SendInput(playerInput);

        if (MENU_CODE_UNSELECT_ITEM == ret) {
            fModifyingItem = false;
            return MENU_CODE_NONE;
        }

        return ret;
    }

    for (short iPlayer = 0; iPlayer < 4; iPlayer++) {
        COutputControl& keys = playerInput->outputControls[iPlayer];

        if (iControllingTeam != -1) {
            // Pay attention to other player's exit button pushes so we can exit when AI is controlling
            if (game_values.playercontrol[iPlayer] != 1 || (iControllingTeam != LookupTeamID(iPlayer) && (!fAllowExitButton || !keys.menu_cancel.fPressed)))
                continue;
        }

        //Up, down, left, right; a held one repeats
        int iDirection = -1;
        bool fHeld = false;
        for (int i = 0; i < 4; i++) {
            if (keys.keys[i].fPressed) {
                iDirection = i;
                m_repeat[iPlayer] = 0;
            }
            fHeld |= keys.keys[i].fDown;
        }
        if (!fHeld)
            m_repeat[iPlayer] = 0;
        else if (++m_repeat[iPlayer] > 24 && m_repeat[iPlayer] % 6 == 0) {
            for (int i = 0; i < 4; i++) {
                if (keys.keys[i].fDown)
                    iDirection = i;
            }
        }

        if (iDirection >= 0 || (keys.menu_random.fPressed && m_currentFocus)) {
            m_cells.clear();
            Cells(m_cells);
            int iAt = -1;
            for (size_t i = 0; i < m_cells.size(); i++) {
                if (m_cells[i].selected)
                    iAt = i;
            }
            if (iAt < 0)
                return MENU_CODE_NONE;
            if (iDirection < 0)
                return Chosen(m_currentFocus->Random(m_part));

            const int iCount = m_cells.size();
            const int iStep = iDirection & 1 ? 1 : -1;
            if (iDirection >= 2) {
                //A line of several cells: go to the next one
                const int iNext = iAt + iStep;
                const bool fJoined = iStep > 0 ? iNext < iCount && m_cells[iNext].joined : m_cells[iAt].joined;
                if (fJoined)
                    Focus(m_cells[iNext].control, m_cells[iNext].part);
                else
                    return Chosen(m_currentFocus->Step(m_part, iStep, keys.menu_scrollfast.fDown));
                return MENU_CODE_NONE;
            }

            //To the line above or below, the cell at the same place
            const auto start = [&](int i) { while (m_cells[i].joined) i--; return i; };
            const int iColumn = iAt - start(iAt);
            int iLine = start(iAt);
            for (int iTry = 0; iTry < iCount; iTry++) {
                if (iStep > 0) {
                    do iLine = (iLine + 1) % iCount; while (m_cells[iLine].joined);
                } else {
                    iLine = start((iLine + iCount - 1) % iCount);
                }
                if (m_cells[iLine].kind != UI_Cell::Info)
                    break;
            }
            int iNew = iLine;
            while (iNew - iLine < iColumn && iNew + 1 < iCount && m_cells[iNew + 1].joined)
                iNew++;
            if (m_cells[iNew].kind != UI_Cell::Info)
                Focus(m_cells[iNew].control, m_cells[iNew].part);
            return MENU_CODE_NONE;
        }

        if (keys.menu_select.fPressed)
            return m_currentFocus ? Chosen(m_currentFocus->Press(m_part)) : MENU_CODE_NONE;

        if (keys.menu_cancel.fPressed)
            return cancelCode;
    }

    return MENU_CODE_NONE;
}

void UI_Menu::RememberCurrent()
{
    m_savedCurrent = m_currentFocus;
}

void UI_Menu::RestoreCurrent()
{
    if (m_currentFocus) {
        m_currentFocus->Modify(false);
        m_currentFocus->Select(false);
    }

    m_currentFocus = m_savedCurrent;

    if (m_currentFocus)
        fModifyingItem = m_currentFocus->Select(true);

    eyeCandy.clean();
}

void UI_Menu::Refresh()
{
    for (const std::unique_ptr<UI_Control>& control : controls) {
        control->Refresh();
    }
}
