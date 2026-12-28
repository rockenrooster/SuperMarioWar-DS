#ifndef UIMENU_H
#define UIMENU_H

#include "eyecandy.h"
#include "ui/Cells.h"
#include "ui/MenuCode.h"

#include <memory>
#include <vector>

class UI_Control;
class CPlayerInput;


class UI_Menu {
public:
    virtual ~UI_Menu() = default;

    void AddControl(UI_Control* control, UI_Control* up, UI_Control* down, UI_Control* left, UI_Control* right);
    void AddNonControl(UI_Control* control);

    /// Sets the initially focused element on opening/resetting the menu.
    void setInitialFocus(UI_Control* control);
    /// The initially focused element on opening/resetting the menu.
    UI_Control* initialFocus() const { return m_initialFocus; }
    /// The currently focused element of the menu.
    UI_Control* currentFocus() const { return m_currentFocus; }

    void SetCancelCode(MenuCodeEnum code) {
        cancelCode = code;
    }

    void ResetMenu();

    MenuCodeEnum SendInput(CPlayerInput* playerInput);
    void Update();
    bool FillsTop() const;
    void Draw();

    template<typename T, typename... Args>
    void AddEyeCandy(Args&&... args) {
        eyeCandy.emplace<T>(std::forward<Args>(args)...);
    }
    void ClearEyeCandy() {
        eyeCandy.clean();
    }

    void RememberCurrent();
    void RestoreCurrent();

    void SetControllingTeam(short teamid) {
        iControllingTeam = teamid;
    }
    short ControllingTeam() const { return iControllingTeam; }
    void SetAllowExit(bool allowExit) {
        fAllowExitButton = allowExit;
    }

    /// DS port: the page on the lower screen.
    void Cells(std::vector<UI_Cell>& cells);
    std::string Title() const;
    const char* Hint() const;
    bool HasBack() const { return cancelCode != MENU_CODE_NONE; }
    /// Only these two can be chosen until EndDialog.
    void BeginDialog(std::string title, UI_Control* yes, UI_Control* no);
    void EndDialog();
    bool InDialog() const { return m_dialog[0]; }
    void setTitle(std::string title) { m_title = std::move(title); }

    bool IsModifying() const {
        return fModifyingItem;
    }

    void Refresh();

protected:
    void DrawFocus();
    void Focus(UI_Control* control, short part);
    MenuCodeEnum Tapped(unsigned cell, unsigned action);
    MenuCodeEnum Chosen(MenuCodeEnum code);

    std::vector<std::unique_ptr<UI_Control>> controls;

    UI_Control* m_initialFocus = nullptr;
    UI_Control* m_currentFocus = nullptr;
    UI_Control* m_savedCurrent = nullptr;
    short m_part = 0;  ///< which cell of the focused control
    short m_repeat[4] {};  ///< frames a direction has been held
    UI_Control* m_dialog[2] {};
    std::string m_dialogTitle, m_title;
    std::vector<UI_Cell> m_cells;

    MenuCodeEnum cancelCode = MENU_CODE_NONE;
    bool fModifyingItem = false;

    CEyecandyContainer eyeCandy;

    short iControllingTeam = -1;
    bool fAllowExitButton = true;
};

#endif // UIMENU_H
