#include "MI_SelectField.h"

#include "input.h"
#include "RandomNumberGenerator.h"
#include "ResourceManager.h"
#include "gfx/gfxSprite.h"
#include "ui/MI_Image.h"

extern CResourceManager* rm;


template<typename T>
MI_SelectField<T>::MI_SelectField(gfxSprite* nspr, short x, short y, std::string name, short width, short indent)
    : UI_Control(x, y)
    , m_spr(nspr)
    , m_name(std::move(name))
    , m_adjustmentY(width > 256 ? 0 : 128)
    , m_width(width)
    , m_indent(indent)
{
    miModifyImageLeft = std::make_unique<MI_Image>(nspr, m_pos.x + indent - 26, m_pos.y + 4, 32, 64, 26, 24, 4, 1, 8);
    miModifyImageLeft->setVisible(false);

    miModifyImageRight = std::make_unique<MI_Image>(nspr, m_pos.x + width - 16, m_pos.y + 4, 32, 88, 26, 24, 4, 1, 8);
    miModifyImageRight->setVisible(false);
}


template<typename T>
MI_SelectField<T>::MI_SelectField(const MI_SelectField<T>& other)
    : UI_Control(other)
    , m_spr(other.m_spr)
    , m_name(other.m_name)
    , mcItemChangedCode(other.mcItemChangedCode)
    , mcControlSelectedCode(other.mcControlSelectedCode)
    , m_autoAdvance(other.m_autoAdvance)
    , m_wraps(other.m_wraps)
    , m_fastScroll(other.m_fastScroll)
    , m_adjustmentY(other.m_adjustmentY)
    , m_width(other.m_width)
    , m_indent(other.m_indent)
    , m_items(other.m_items)
    , m_goodRandomIndices(other.m_goodRandomIndices)
    , m_outputPtr(other.m_outputPtr)
{
    setCurrentIndex(other.m_index);

    miModifyImageLeft = std::make_unique<MI_Image>(m_spr, m_pos.x + m_indent - 26, m_pos.y + 4, 32, 64, 26, 24, 4, 1, 8);
    miModifyImageLeft->setVisible(false);

    miModifyImageRight = std::make_unique<MI_Image>(m_spr, m_pos.x + m_width - 16, m_pos.y + 4, 32, 88, 26, 24, 4, 1, 8);
    miModifyImageRight->setVisible(false);
}


template<typename T>
void MI_SelectField<T>::Cells(std::vector<UI_Cell>& cells)
{
    UI_Cell cell;
    cell.kind = fDisable ? UI_Cell::Info : UI_Cell::Choice;
    cell.label = m_name;
    if (!m_items.empty())
        cell.value = currentItem().name;
    cell.left = m_wraps || m_index > 0;
    cell.right = m_wraps || m_index + 1 < m_items.size();
    cells.push_back(std::move(cell));
}

template<typename T>
MenuCodeEnum MI_SelectField<T>::Press(short)
{
    if (fDisable)
        return MENU_CODE_NONE;
    if (MENU_CODE_NONE != mcControlSelectedCode)
        return mcControlSelectedCode;
    return moveNext() ? mcItemChangedCode : MENU_CODE_NONE;
}

template<typename T>
MenuCodeEnum MI_SelectField<T>::Step(short, int direction, bool fast)
{
    if (fDisable)
        return MENU_CODE_NONE;
    bool fMoved = false;
    for (int i = fast ? (m_wraps && !m_fastScroll ? 5 : 10) : 1; i > 0; i--) {
        const bool fMore = direction > 0 ? moveNext() : movePrev();
        fMoved |= fMore;
        if (!fMore)
            break;
    }
    return fMoved ? mcItemChangedCode : MENU_CODE_NONE;
}

template<typename T>
MenuCodeEnum MI_SelectField<T>::Random(short)
{
    return !fDisable && moveRandom() ? mcItemChangedCode : MENU_CODE_NONE;
}

template<typename T>
void MI_SelectField<T>::Refresh()
{
    if (m_outputPtr)
        setCurrentValue(*m_outputPtr);
}


template<typename T>
T MI_SelectField<T>::randomValue() const
{
    const size_t idx = m_goodRandomIndices.at(RANDOM_INT(m_goodRandomIndices.size()));
    return m_items.at(idx).value;
}


template<typename T>
bool MI_SelectField<T>::setCurrentValue(T value)
{
    const size_t prev_idx = m_index;

    for (m_index = 0; m_index < m_items.size(); m_index++) {
        if (m_items[m_index].value == value) {
            updateOutput();
            return true;
        }
    }

    m_index = prev_idx;
    return false;
}


template<typename T>
bool MI_SelectField<T>::setCurrentIndex(size_t index)
{
    if (index < m_items.size()) {
        m_index = index;
        updateOutput();
        return true;
    }
    return false;
}


template<typename T>
void MI_SelectField<T>::updateOutput() const
{
    if (m_outputPtr)
        *m_outputPtr = currentValue();
}


template<typename T>
SF_ListItem<T>& MI_SelectField<T>::add(std::string name, T value, bool goodRandom)
{
    size_t new_idx = m_items.size();
    m_items.emplace_back(std::move(name), std::move(value));
    m_index = 0;

    if (goodRandom)
        m_goodRandomIndices.push_back(new_idx);

    return m_items.back();
}


template<typename T>
void MI_SelectField<T>::clear()
{
    m_items.clear();
    m_goodRandomIndices.clear();
}


template<typename T>
void MI_SelectField<T>::hideItem(T value, bool hide)
{
    for (Item& item : m_items) {
        if (item.value == value)
            item.hidden = hide;
    }
    if (currentItem().hidden)
        moveNext() || movePrev();
}


template<typename T>
void MI_SelectField<T>::hideAllItems(bool hide)
{
    for (Item& item : m_items) {
        item.hidden = hide;
    }
}


template<typename T>
bool MI_SelectField<T>::moveNext()
{
    if (m_items.empty())
        return false;

    // stop when detecting a restart or a loop
    const size_t stop_idx = m_wraps ? m_index : 0;

    while (true) {
        m_index = (m_index + 1) % m_items.size();
        if (m_index == stop_idx)
            break;
        if (!currentItem().hidden) {
            updateOutput();
            return true;
        }
    }

    return false;
}


template<typename T>
bool MI_SelectField<T>::movePrev()
{
    if (m_items.empty())
        return false;

    // stop when detecting a restart or a loop
    const size_t stop_idx = m_wraps ? m_index : (m_items.size() - 1);

    while (true) {
        m_index = (m_index + m_items.size() - 1) % m_items.size();
        if (m_index == stop_idx)
            break;
        if (!currentItem().hidden) {
            updateOutput();
            return true;
        }
    }

    return false;
}


template<typename T>
bool MI_SelectField<T>::moveRandom()
{
    std::vector<size_t> valid_indices;
    valid_indices.reserve(m_items.size());

    for (size_t idx = 0; idx < m_items.size(); idx++) {
        if (!m_items[idx].hidden && idx != m_index)
            valid_indices.push_back(idx);
    }
    if (valid_indices.size() <= 1)
        return false;

    m_index = valid_indices[RANDOM_INT(valid_indices.size())];
    updateOutput();
    return true;
}


// Actual typed classes

template class MI_SelectField<bool>;
template class MI_SelectField<short>;

#include "MatchTypes.h"
template class MI_SelectField<Boss>;
template class MI_SelectField<MatchType>;
template class MI_SelectField<Minigame>;

#include "EyecandyStyles.h"
template class MI_SelectField<AwardStyle>;
template class MI_SelectField<ScoreboardStyle>;
template class MI_SelectField<SpawnStyle>;

#include "GameplayStyles.h"
template class MI_SelectField<BoomerangStyle>;
template class MI_SelectField<DeathStyle>;
template class MI_SelectField<JailStyle>;
template class MI_SelectField<ScoringStyle>;
template class MI_SelectField<ShieldStyle>;
template class MI_SelectField<StarStyle>;
template class MI_SelectField<TeamCollisionStyle>;
template class MI_SelectField<TournamentControlStyle>;
template class MI_SelectField<WarpLockStyle>;
