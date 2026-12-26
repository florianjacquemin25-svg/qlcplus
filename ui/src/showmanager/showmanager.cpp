/*
  Q Light Controller
  showmanager.cpp

  Copyright (C) Massimo Callegari

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at

      http://www.apache.org/licenses/LICENSE-2.0.txt

  Unless required by applicable law or agreed to in writing, software
  distributed under the License is distributed on an "AS IS" BASIS,
  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
  See the License for the specific language governing permissions and
  limitations under the License.
*/

#include <QInputDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QDialog>
#include <QColorDialog>
#include <QMessageBox>
#include <climits>
#include <QFileDialog>
#include <QVBoxLayout>
#include <QMouseEvent>
#include <QScrollBar>
#include <QComboBox>
#include <QSplitter>
#include <QSettings>
#include <QToolBar>
#include <QSpinBox>
#include <QLabel>
#include <QDebug>
#include <QUrl>

#include "functionselection.h"
#include "audioplugincache.h"
#include "rgbmatrixeditor.h"
#include "multitrackview.h"
#include "reapersync.h"
#include "remotecontrol.h"
#include "chasereditor.h"
#include "audioeditor.h"
#include "efxeditor.h"
#include "videoeditor.h"
#include "showmanager.h"
#include "sceneeditor.h"
#include "timingstool.h"
#include "qlcmacros.h"
#include "sequence.h"
#include "chaser.h"

#define SETTINGS_HSPLITTER "showmanager/hsplitter"
#define SETTINGS_VSPLITTER "showmanager/vsplitter"

ShowManager* ShowManager::s_instance = NULL;

ShowManager::ShowManager(QWidget* parent, Doc* doc)
    : QWidget(parent)
    , m_doc(doc)
    , m_show(NULL)
    , m_currentTrack(NULL)
    , m_currentScene(NULL)
    , m_sceneEditor(NULL)
    , m_currentEditor(NULL)
    , m_editorFunctionID(Function::invalidId())
    , m_selectedShowIndex(-1)
    , cursorMovedDuringPause(false)
    , m_splitter(NULL)
    , m_vsplitter(NULL)
    , m_showview(NULL)
    , m_toolbar(NULL)
    , m_showsCombo(NULL)
    , m_addShowAction(NULL)
    , m_addTrackAction(NULL)
    , m_addSequenceAction(NULL)
    , m_addAudioAction(NULL)
    , m_addVideoAction(NULL)
    , m_copyAction(NULL)
    , m_pasteAction(NULL)
    , m_deleteAction(NULL)
    , m_colorAction(NULL)
    , m_lockAction(NULL)
    , m_timingsAction(NULL)
    , m_snapGridAction(NULL)
    , m_stopAction(NULL)
    , m_playAction(NULL)
    , m_syncAction(NULL)
    , m_syncConfigAction(NULL)
    , m_reaperSync(NULL)
    , m_remote(NULL)
    , m_clipBufferShowID(Function::invalidId())
    , m_selectAllAction(NULL)
{
    Q_ASSERT(s_instance == NULL);
    s_instance = this;

    Q_ASSERT(doc != NULL);

    new QVBoxLayout(this);
    layout()->setContentsMargins(0, 0, 0, 0);
    layout()->setSpacing(0);

    initActions();
    initToolbar();

    m_splitter = new QSplitter(Qt::Vertical, this);
    layout()->addWidget(m_splitter);
    //initMultiTrackView();
    m_showview = new MultiTrackView();
    // add container for multitrack & function editors view
    QWidget* gcontainer = new QWidget(this);
    m_splitter->addWidget(gcontainer);
    gcontainer->setLayout(new QVBoxLayout);
    gcontainer->layout()->setContentsMargins(0, 0, 0, 0);

    m_showview->setRenderHint(QPainter::Antialiasing);
    m_showview->setAcceptDrops(true);
    m_showview->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    m_showview->setBackgroundBrush(QBrush(QColor(88, 88, 88, 255), Qt::SolidPattern));
    connect(m_showview, SIGNAL(viewClicked(QMouseEvent *)),
            this, SLOT(slotViewClicked(QMouseEvent *)));

    connect(m_showview, SIGNAL(showItemMoved(ShowItem*,quint32,bool)),
            this, SLOT(slotShowItemMoved(ShowItem*,quint32,bool)));
    connect(m_showview, SIGNAL(rubberBandSelected()),
            this, SLOT(slotRubberBandSelected()));
    connect(m_showview, SIGNAL(makeUniqueRequested(ShowItem*)),
            this, SLOT(slotMakeUnique(ShowItem*)));
    connect(m_showview, SIGNAL(timeChanged(quint32)),
            this, SLOT(slotUpdateTime(quint32)));
    connect(m_showview, SIGNAL(trackClicked(Track*)),
            this, SLOT(slotTrackClicked(Track*)));
    connect(m_showview, SIGNAL(trackDoubleClicked(Track*)),
            this, SLOT(slotTrackDoubleClicked(Track*)));
    connect(m_showview, SIGNAL(trackMoved(Track*,int)),
            this, SLOT(slotTrackMoved(Track*,int)));
    connect(m_showview, SIGNAL(trackDelete(Track*)),
            this, SLOT(slotTrackDelete(Track*)));

    // split the multitrack view into two (left: tracks, right: function editors)
    m_vsplitter = new QSplitter(Qt::Horizontal, this);
    m_splitter->widget(0)->layout()->addWidget(m_vsplitter);
    QWidget* mcontainer = new QWidget(this);
    mcontainer->setLayout(new QHBoxLayout);
    mcontainer->layout()->setContentsMargins(0, 0, 0, 0);
    m_vsplitter->addWidget(mcontainer);
    m_vsplitter->widget(0)->layout()->addWidget(m_showview);

    // add container for function editors
    QWidget* ccontainer = new QWidget(this);
    m_vsplitter->addWidget(ccontainer);
    ccontainer->setLayout(new QVBoxLayout);
    ccontainer->layout()->setContentsMargins(0, 0, 0, 0);
    m_vsplitter->widget(1)->hide();

    // add container for scene editor
    QWidget* container = new QWidget(this);
    m_splitter->addWidget(container);
    container->setLayout(new QVBoxLayout);
    container->layout()->setContentsMargins(0, 0, 0, 0);
    m_splitter->widget(1)->hide();

    connect(m_doc, SIGNAL(clearing()), this, SLOT(slotDocClearing()));
    connect(m_doc, SIGNAL(functionRemoved(quint32)), this, SLOT(slotFunctionRemoved(quint32)));
    connect(m_doc, SIGNAL(loaded()), this, SLOT(slotDocLoaded()));

    QSettings settings;
    QVariant var = settings.value(SETTINGS_HSPLITTER);
    if (var.isValid() == true)
        m_splitter->restoreState(var.toByteArray());
    else
        m_splitter->setSizes(QList <int> () << int(this->width() / 2) << int(this->width() / 2));

    QVariant var2 = settings.value(SETTINGS_VSPLITTER);
    if (var2.isValid() == true)
        m_vsplitter->restoreState(var2.toByteArray());
    else
        m_vsplitter->setSizes(QList <int> () << int(this->width() / 2) << int(this->width() / 2));

    // restore the Reaper Sync state of the previous session
    if (settings.value("reapersync/enabled", false).toBool())
        m_syncAction->setChecked(true);

    // Remote control (Stream Deck...): local OSC port, on by default.
    // QSettings: remote/enabled (bool) and remote/port (default 7701)
    if (settings.value("remote/enabled", true).toBool())
    {
        int rport = settings.value("remote/port", 7701).toInt();
        if (rport < 1 || rport > 65535)
            rport = 7701;
        m_remote = new RemoteControl(this);
        if (m_remote->start(quint16(rport)) == false)
            qWarning() << "[ShowManager] remote control disabled: UDP port" << rport << "unavailable";
    }
}

ShowManager::~ShowManager()
{
    QSettings settings;
    settings.setValue(SETTINGS_HSPLITTER, m_splitter->saveState());
    settings.setValue(SETTINGS_VSPLITTER, m_vsplitter->saveState());

    ShowManager::s_instance = NULL;
}

ShowManager* ShowManager::instance()
{
    return s_instance;
}

void ShowManager::clearContents()
{
    hideRightEditor();
    showSceneEditor(NULL);
    m_showview->resetView();
    m_showsCombo->clear();
    m_show = NULL;
    m_currentScene = NULL;
    m_currentTrack = NULL;
}

void ShowManager::initActions()
{
    /* Manage actions */
    m_addShowAction = new QAction(QIcon(":/show.png"),
                                   tr("New s&how"), this);
    m_addShowAction->setShortcut(QKeySequence("CTRL+H"));
    connect(m_addShowAction, SIGNAL(triggered(bool)),
            this, SLOT(slotAddShow()));

    m_addTrackAction = new QAction(QIcon(":/edit_add.png"),
                                   tr("Add a &track or an existing function"), this);
    m_addTrackAction->setShortcut(QKeySequence("CTRL+N"));
    connect(m_addTrackAction, SIGNAL(triggered(bool)),
            this, SLOT(slotAddItem()));

    m_addSequenceAction = new QAction(QIcon(":/sequence.png"),
                                    tr("New s&equence"), this);
    m_addSequenceAction->setShortcut(QKeySequence("CTRL+E"));
    connect(m_addSequenceAction, SIGNAL(triggered(bool)),
            this, SLOT(slotAddSequence()));

    m_addAudioAction = new QAction(QIcon(":/audio.png"),
                                    tr("New &audio"), this);
    // CTRL+A is used to select all the items
    m_addAudioAction->setShortcut(QKeySequence("CTRL+SHIFT+A"));
    connect(m_addAudioAction, SIGNAL(triggered(bool)),
            this, SLOT(slotAddAudio()));

    m_addVideoAction = new QAction(QIcon(":/video.png"),
                                    tr("New vi&deo"), this);
    m_addVideoAction->setShortcut(QKeySequence("CTRL+D"));
    connect(m_addVideoAction, SIGNAL(triggered(bool)),
            this, SLOT(slotAddVideo()));

    /* Edit actions */
    m_selectAllAction = new QAction(tr("Select &all"), this);
    m_selectAllAction->setShortcut(QKeySequence("CTRL+A"));
    m_selectAllAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    connect(m_selectAllAction, SIGNAL(triggered(bool)),
            this, SLOT(slotSelectAll()));
    addAction(m_selectAllAction);

    m_copyAction = new QAction(QIcon(":/editcopy.png"),
                                tr("&Copy"), this);
    m_copyAction->setShortcut(QKeySequence("CTRL+C"));
    connect(m_copyAction, SIGNAL(triggered(bool)),
            this, SLOT(slotCopy()));
    m_copyAction->setEnabled(false);

    m_pasteAction = new QAction(QIcon(":/editpaste.png"),
                               tr("&Paste"), this);
    m_pasteAction->setShortcut(QKeySequence("CTRL+V"));
    connect(m_pasteAction, SIGNAL(triggered(bool)),
            this, SLOT(slotPaste()));
    m_pasteAction->setEnabled(false);

    m_deleteAction = new QAction(QIcon(":/editdelete.png"),
                                 tr("&Delete"), this);
    m_deleteAction->setShortcut(QKeySequence("Delete"));
    connect(m_deleteAction, SIGNAL(triggered(bool)),
            this, SLOT(slotDelete()));
    m_deleteAction->setEnabled(false);

    m_colorAction = new QAction(QIcon(":/color.png"),
                                tr("Change Co&lor"), this);
    m_colorAction->setShortcut(QKeySequence("CTRL+L"));
    connect(m_colorAction, SIGNAL(triggered(bool)),
           this, SLOT(slotChangeColor()));
    m_colorAction->setEnabled(false);

    m_lockAction = new QAction(QIcon(":/lock.png"),
                               tr("Lock item"), this);
    m_lockAction->setShortcut(QKeySequence("CTRL+K"));
    connect(m_lockAction, SIGNAL(triggered()),
            this, SLOT(slotChangeLock()));
    m_lockAction->setEnabled(false);

    m_timingsAction = new QAction(QIcon(":/speed.png"),
                                  tr("Item start time and duration"), this);
    m_timingsAction->setShortcut(QKeySequence("CTRL+T"));
    connect(m_timingsAction, SIGNAL(triggered()),
            this, SLOT(slotShowTimingsTool()));
    m_timingsAction->setEnabled(false);

    m_snapGridAction = new QAction(QIcon(":/grid.png"),
                                   tr("Snap to &Grid"), this);
    m_snapGridAction->setShortcut(QKeySequence("CTRL+G"));
    m_snapGridAction->setCheckable(true);
    connect(m_snapGridAction, SIGNAL(triggered(bool)),
           this, SLOT(slotToggleSnapToGrid(bool)));

    m_stopAction = new QAction(QIcon(":/player_stop.png"),
                                 tr("St&op"), this);
    m_stopAction->setShortcut(QKeySequence("CTRL+SPACE"));
    connect(m_stopAction, SIGNAL(triggered(bool)),
            this, SLOT(slotStopPlayback()));

    m_playAction = new QAction(QIcon(":/player_play.png"),
                                 tr("&Play"), this);
    m_playAction->setShortcut(QKeySequence("SPACE"));
    connect(m_playAction, SIGNAL(triggered(bool)),
            this, SLOT(slotStartPlayback()));

    m_syncAction = new QAction(tr("Reaper Sync"), this);
    m_syncAction->setCheckable(true);
    m_syncAction->setToolTip(tr("Follow REAPER transport and position (OSC)"));
    connect(m_syncAction, SIGNAL(toggled(bool)),
            this, SLOT(slotSyncToggled(bool)));

    m_syncConfigAction = new QAction(tr("Sync..."), this);
    m_syncConfigAction->setToolTip(tr("Reaper Sync settings (UDP port, offset)"));
    connect(m_syncConfigAction, SIGNAL(triggered(bool)),
            this, SLOT(slotSyncConfig()));
}

void ShowManager::initToolbar()
{
    // Add a toolbar to the dock area
    m_toolbar = new QToolBar("Show Manager", this);
    m_toolbar->setFloatable(false);
    m_toolbar->setMovable(false);
    layout()->addWidget(m_toolbar);
    m_toolbar->addAction(m_addShowAction);
    m_showsCombo = new QComboBox();
    m_showsCombo->setFixedWidth(250);
    m_showsCombo->setMaxVisibleItems(30);
    connect(m_showsCombo, SIGNAL(currentIndexChanged(int)),
            this, SLOT(slotShowsComboChanged(int)));
    m_toolbar->addWidget(m_showsCombo);
    m_toolbar->addSeparator();

    m_toolbar->addAction(m_addTrackAction);
    m_toolbar->addAction(m_addSequenceAction);
    m_toolbar->addAction(m_addAudioAction);
    m_toolbar->addAction(m_addVideoAction);

    m_toolbar->addSeparator();
    m_toolbar->addAction(m_copyAction);
    m_toolbar->addAction(m_pasteAction);
    m_toolbar->addAction(m_deleteAction);
    m_toolbar->addSeparator();

    m_toolbar->addAction(m_colorAction);
    m_toolbar->addAction(m_lockAction);
    m_toolbar->addAction(m_timingsAction);
    m_toolbar->addAction(m_snapGridAction);
    m_toolbar->addSeparator();

    // Time label and playback buttons
    m_timeLabel = new QLabel("00:00:00.00");
    m_timeLabel->setFixedWidth(150);
    m_timeLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    QFont timeFont = QApplication::font();
    timeFont.setBold(true);
    timeFont.setPixelSize(20);
    m_timeLabel->setFont(timeFont);
    m_toolbar->addWidget(m_timeLabel);
    m_toolbar->addSeparator();

    m_toolbar->addAction(m_stopAction);
    m_toolbar->addAction(m_playAction);
    m_toolbar->addSeparator();
    m_toolbar->addAction(m_syncAction);
    m_toolbar->addAction(m_syncConfigAction);

    /* Create an empty widget between help items to flush them to the right */
    QWidget* widget = new QWidget(this);
    widget->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    m_toolbar->addWidget(widget);

    /* Add time division elements */
    QLabel* timeLabel = new QLabel(tr("Time division:"));
    m_toolbar->addWidget(timeLabel);

    m_timeDivisionCombo = new QComboBox();
    m_timeDivisionCombo->setFixedWidth(100);
    m_timeDivisionCombo->addItem(tr("Time"), Show::Time);
    m_timeDivisionCombo->addItem("BPM 4/4", Show::BPM_4_4);
    m_timeDivisionCombo->addItem("BPM 3/4", Show::BPM_3_4);
    m_timeDivisionCombo->addItem("BPM 2/4", Show::BPM_2_4);
    m_toolbar->addWidget(m_timeDivisionCombo);
    connect(m_timeDivisionCombo, SIGNAL(currentIndexChanged(int)),
            this, SLOT(slotTimeDivisionTypeChanged(int)));

    m_bpmField = new QSpinBox();
    m_bpmField->setFixedWidth(70);
    m_bpmField->setMinimum(10);
    m_bpmField->setMaximum(240);
    m_bpmField->setValue(120);
    m_bpmField->setEnabled(false);
    m_toolbar->addWidget(m_bpmField);
    connect(m_bpmField, SIGNAL(valueChanged(int)),
            this, SLOT(slotBPMValueChanged(int)));
}

/*********************************************************************
 * Shows combo
 *********************************************************************/
void ShowManager::updateShowsCombo()
{
    int oldIndex = m_showsCombo->currentIndex();

    // protect poor Show Manager from drawing all the shows
    disconnect(m_showsCombo, SIGNAL(currentIndexChanged(int)),
            this, SLOT(slotShowsComboChanged(int)));

    m_showsCombo->clear();
    foreach (Function* f, m_doc->functionsByType(Function::ShowType))
    {
        // Insert in ascii order
        int insertPosition = 0;
        while (insertPosition < m_showsCombo->count() &&
               QString::localeAwareCompare(m_showsCombo->itemText(insertPosition), f->name()) <= 0)
                    ++insertPosition;
        m_showsCombo->insertItem(insertPosition, f->name(), QVariant(f->id()));
    }
    if (m_showsCombo->count() > 0)
    {
        m_addTrackAction->setEnabled(true);
    }
    else
    {
        m_addTrackAction->setEnabled(false);
        m_addSequenceAction->setEnabled(false);
        m_addAudioAction->setEnabled(false);
        m_addVideoAction->setEnabled(false);
    }

    if (m_show == NULL || m_show->getTracksCount() == 0)
    {
        m_deleteAction->setEnabled(false);
        m_pasteAction->setEnabled(false);
    }
    else
    {
        if (m_doc->clipboard()->hasFunction())
            m_pasteAction->setEnabled(true);
        m_deleteAction->setEnabled(true);
    }

    connect(m_showsCombo, SIGNAL(currentIndexChanged(int)),
            this, SLOT(slotShowsComboChanged(int)));

    if (m_showsCombo->count() == 0)
    {
        m_showview->resetView();
        m_show = NULL;
        m_currentScene = NULL;
        m_currentTrack = NULL;
        return;
    }

    if (m_selectedShowIndex < 0 || m_selectedShowIndex >= m_showsCombo->count())
        m_selectedShowIndex = 0;

    m_showsCombo->setCurrentIndex(m_selectedShowIndex);

    if (oldIndex != m_selectedShowIndex)
        updateMultiTrackView();
}

void ShowManager::slotShowsComboChanged(int idx)
{
    qDebug() << Q_FUNC_INFO << "Idx: " << idx;
    if (m_selectedShowIndex != idx)
    {
        m_selectedShowIndex = idx;
        hideRightEditor();
        updateMultiTrackView();
    }
}

void ShowManager::showSceneEditor(Scene *scene)
{
    if (m_sceneEditor != NULL)
    {
        emit functionManagerActive(false);
        m_splitter->widget(1)->layout()->removeWidget(m_sceneEditor);
        m_splitter->widget(1)->hide();
        delete m_sceneEditor;
        m_sceneEditor = NULL;
    }

    if (scene == NULL)
        return;

    if (this->isVisible())
    {
        m_sceneEditor = new SceneEditor(m_splitter->widget(1), scene, m_doc, false);
        if (m_sceneEditor != NULL)
        {
            m_splitter->widget(1)->layout()->addWidget(m_sceneEditor);
            m_splitter->widget(1)->show();

            connect(this, SIGNAL(functionManagerActive(bool)),
                    m_sceneEditor, SLOT(slotFunctionManagerActive(bool)));
        }
    }
}

void ShowManager::hideRightEditor()
{
    if (m_currentEditor != NULL)
    {
        m_vsplitter->widget(1)->layout()->removeWidget(m_currentEditor);
        m_vsplitter->widget(1)->hide();
        delete m_currentEditor;
        m_currentEditor = NULL;
        m_editorFunctionID = Function::invalidId();
    }
}

void ShowManager::showRightEditor(Function *function)
{
    if (function != NULL && m_editorFunctionID == function->id())
        return;

    hideRightEditor();

    if (function == NULL || this->isVisible() == false)
        return;

    if (function->type() == Function::ChaserType)
    {
        Chaser *chaser = qobject_cast<Chaser*> (function);
        m_currentEditor = new ChaserEditor(m_vsplitter->widget(1), chaser, m_doc);
        if (m_currentEditor != NULL)
        {
            connect(m_currentEditor, SIGNAL(stepSelectionChanged(int)),
                    this, SLOT(slotStepSelectionChanged(int)));
        }
    }
    else if (function->type() == Function::SequenceType)
    {
        Sequence *sequence = qobject_cast<Sequence*> (function);
        m_currentEditor = new ChaserEditor(m_vsplitter->widget(1), sequence, m_doc);
        if (m_currentEditor != NULL)
        {
            ChaserEditor *editor = qobject_cast<ChaserEditor*>(m_currentEditor);

            editor->showOrderAndDirection(false);

            /** Signal from chaser editor to scene editor.
             *  When a step is clicked apply values immediately */
            connect(m_currentEditor, SIGNAL(applyValues(QList<SceneValue>&)),
                    m_sceneEditor, SLOT(slotSetSceneValues(QList <SceneValue>&)));

            /** Signal from scene editor to chaser editor.
             *  When a fixture value is changed, update the selected chaser step */
            connect(m_sceneEditor, SIGNAL(fixtureValueChanged(SceneValue,bool)),
                    m_currentEditor, SLOT(slotUpdateCurrentStep(SceneValue,bool)));

            connect(m_currentEditor, SIGNAL(stepSelectionChanged(int)),
                    this, SLOT(slotStepSelectionChanged(int)));
        }
    }
    else if (function->type() == Function::AudioType)
    {
        m_currentEditor = new AudioEditor(m_vsplitter->widget(1), qobject_cast<Audio*> (function), m_doc);
    }
    else if (function->type() == Function::RGBMatrixType)
    {
        m_currentEditor = new RGBMatrixEditor(m_vsplitter->widget(1), qobject_cast<RGBMatrix*> (function), m_doc);
    }
    else if (function->type() == Function::EFXType)
    {
        m_currentEditor = new EFXEditor(m_vsplitter->widget(1), qobject_cast<EFX*> (function), m_doc);
    }
    else if (function->type() == Function::VideoType)
    {
        m_currentEditor = new VideoEditor(m_vsplitter->widget(1), qobject_cast<Video*> (function), m_doc);
    }
    else
        return;

    if (m_currentEditor != NULL)
    {
        m_vsplitter->widget(1)->layout()->addWidget(m_currentEditor);
        m_vsplitter->widget(1)->show();
        m_currentEditor->show();
        m_editorFunctionID = function->id();
    }

}

void ShowManager::slotAddShow()
{
    bool ok;
    QString defaultName = QString("%1 %2").arg(tr("New Show")).arg(m_doc->nextFunctionID());
    QString showName = QInputDialog::getText(this, tr("Show name setup"),
                                         tr("Show name:"), QLineEdit::Normal,
                                         defaultName, &ok);

    if (ok == true)
    {
        m_show = new Show(m_doc);
        if (showName.isEmpty() == false)
            m_show->setName(showName);
        else
            m_show->setName(defaultName);
        Function *f = qobject_cast<Function*>(m_show);
        if (m_doc->addFunction(f) == true)
        {
            // modify the new selected Show index
            int insertPosition = 0;
            while (insertPosition < m_showsCombo->count() &&
                    QString::localeAwareCompare(m_showsCombo->itemText(insertPosition), m_show->name()) <= 0)
                ++insertPosition;
            m_selectedShowIndex = insertPosition;
            updateShowsCombo();
            m_copyAction->setEnabled(false);
            if (m_doc->clipboard()->hasFunction())
                m_pasteAction->setEnabled(true);
            showSceneEditor(NULL);
            hideRightEditor();
            m_currentScene = NULL;
            m_currentTrack = NULL;
        }
    }
}

void ShowManager::slotAddItem()
{
    if (m_show == NULL)
        return;

    FunctionSelection fs(this, m_doc);
    // Forbid self-containment
    QList<quint32> disabledList;
    foreach (Function* function, m_doc->functions())
    {
        if (function->contains(m_show->id()))
            disabledList << function->id();
    }
    fs.setDisabledFunctions(disabledList);

    fs.setMultiSelection(false);
    fs.setFilter(Function::SceneType | Function::ChaserType | Function::SequenceType | Function::AudioType | Function::RGBMatrixType | Function::EFXType);
    fs.disableFilters(Function::ShowType | Function::ScriptType | Function::CollectionType);
    fs.showNewTrack(true);

    if (fs.exec() == QDialog::Accepted)
    {
        QList <quint32> ids = fs.selection();
        if (ids.count() == 0)
            return;
        quint32 selectedID = ids.first();

        /**
         * Here there are 8 cases:
         * 1) a new empty track
         * 2) an existing scene: create a new track with a 10 seconds Sequence
         * 3) an existing sequence
         *    3.1) append to an existing track
         *    3.2) create a new track bound to the Sequence's Scene ID
         * 4) an existing chaser
         *    4.1) append to the selected track
         *    4.3) create a new track
         * 5) an existing audio:
         *    5.1) append to the selected track
         *    5.2) create a new track
         * 6) an existing RGB Matrix:
         *    6.1) append to the selected track
         *    6.2) create a new track
         * 7) an existing EFX:
         *    7.1) append to the selected track
         *    7.2) create a new track
         * 8) an existing video:
         *    8.1) append to the selected track
         *    8.2) create a new track
         **/

        bool createTrack = false;
        quint32 newTrackBoundID = Function::invalidId();

        if (selectedID == Function::invalidId())
        {
            createTrack = true;
        }
        else
        {
            Function *selectedFunc = m_doc->function(selectedID);
            if (selectedFunc == NULL) // maybe a popup here ?
                return;

            /** 2) an existing scene */
            if (selectedFunc->type() == Function::SceneType)
            {
                m_currentScene = qobject_cast<Scene*>(selectedFunc);
                newTrackBoundID = selectedFunc->id();
                createTrack = true;
            }
            else if (selectedFunc->type() == Function::ChaserType)
            {
                /** 4.1) add chaser to the currently selected track */
                if (m_currentTrack != NULL)
                {
                    m_showview->addSequence(qobject_cast<Chaser*>(selectedFunc), m_currentTrack);
                    m_doc->setModified();
                    return;
                }
                /** 4.2) It is necessary to create a new track (below) */
                createTrack = true;
            }
            else if (selectedFunc->type() == Function::SequenceType)
            {
                Sequence *sequence = qobject_cast<Sequence*>(selectedFunc);
                quint32 chsSceneID = sequence->boundSceneID();
                foreach (Track *track, m_show->tracks())
                {
                    /** 3.1) append to an existing track */
                    if (track->getSceneID() == chsSceneID)
                    {
                        Sequence *newSequence = qobject_cast<Sequence*>(sequence->createCopy(m_doc, true));
                        newSequence->setName(sequence->name() + tr(" (Copy)"));
                        newSequence->setDirection(Function::Forward);
                        newSequence->setRunOrder(Function::SingleShot);
                        m_showview->addSequence(newSequence, track);
                        m_doc->setModified();
                        return;
                    }
                }
                /** 3.2) It is necessary to create a new track (below) */
                createTrack = true;
                newTrackBoundID = sequence->boundSceneID();
                m_currentScene = qobject_cast<Scene*>(m_doc->function(newTrackBoundID));
            }
            else if (selectedFunc->type() == Function::AudioType)
            {
                /** 5.1) add audio to the currently selected track */
                if (m_currentTrack != NULL)
                {
                    m_showview->addAudio(qobject_cast<Audio*>(selectedFunc), m_currentTrack);
                    m_doc->setModified();
                    return;
                }
                /** 5.2) It is necessary to create a new track (below) */
                createTrack = true;
            }
            else if (selectedFunc->type() == Function::RGBMatrixType)
            {
                /** 6.1) add RGB Matrix to the currently selected track */
                if (m_currentTrack != NULL)
                {
                    m_showview->addRGBMatrix(qobject_cast<RGBMatrix*>(selectedFunc), m_currentTrack);
                    m_doc->setModified();
                    return;
                }
                /** 6.2) It is necessary to create a new track (below) */
                createTrack = true;
            }
            else if (selectedFunc->type() == Function::EFXType)
            {
                /** 7.1) add EFX to the currently selected track */
                if (m_currentTrack != NULL)
                {
                    m_showview->addEFX(qobject_cast<EFX*>(selectedFunc), m_currentTrack);
                    m_doc->setModified();
                    return;
                }
                /** 7.2) It is necessary to create a new track (below) */
                createTrack = true;
            }
            else if (selectedFunc->type() == Function::VideoType)
            {
                /** 8.1) add video to the currently selected track */
                if (m_currentTrack != NULL)
                {
                    m_showview->addVideo(qobject_cast<Video*>(selectedFunc), m_currentTrack);
                    m_doc->setModified();
                    return;
                }
                /** 8.2) It is necessary to create a new track (below) */
                createTrack = true;
            }
        }

        if (createTrack == true)
        {
            Track* newTrack = new Track(newTrackBoundID);
            if (newTrackBoundID != Function::invalidId() && m_currentScene != NULL)
                newTrack->setName(m_currentScene->name());
            else
                newTrack->setName(tr("Track %1").arg(m_show->tracks().count() + 1));

            m_show->addTrack(newTrack);
            m_showview->addTrack(newTrack);
            m_currentTrack = newTrack;
            if (newTrackBoundID == Function::invalidId())
                m_currentScene = NULL;
            else
                m_currentScene = qobject_cast<Scene*>(m_doc->function(newTrackBoundID));
        }

        if (selectedID != Function::invalidId())
        {
            Function *selectedFunc = m_doc->function(selectedID);
            if (selectedFunc == NULL) // maybe a popup here ?
                return;

            /** 2) create a 10 seconds Sequence on the current track */
            if (selectedFunc->type() == Function::SceneType)
            {
                Function* f = new Sequence(m_doc);
                Sequence *sequence = qobject_cast<Sequence*> (f);
                sequence->setBoundSceneID(m_currentScene->id());
                if (m_doc->addFunction(f) == true)
                {
                    sequence->setDirection(Function::Forward);
                    sequence->setRunOrder(Function::SingleShot);
                    sequence->setDurationMode(Chaser::PerStep);
                    m_currentScene->setVisible(false);
                    f->setName(QString("%1 %2").arg(tr("New Sequence")).arg(f->id()));
                    m_showview->addSequence(sequence, m_currentTrack);
                    ChaserStep step(m_currentScene->id(), m_currentScene->fadeInSpeed(), 10000, m_currentScene->fadeOutSpeed());
                    step.note = QString();
                    step.values.append(m_currentScene->values());
                    sequence->addStep(step);
                }
            }
            else if (selectedFunc->type() == Function::ChaserType)
            {
                /** 4.2) add chaser to the new track */
                m_showview->addSequence(qobject_cast<Chaser*>(selectedFunc), m_currentTrack);
            }
            else if (selectedFunc->type() == Function::SequenceType)
            {
                /** 3.2) create a new Scene and bind a Sequence clone to it */
                Sequence *sequence = qobject_cast<Sequence*>(selectedFunc);
                Sequence *newSequence = qobject_cast<Sequence*>(sequence->createCopy(m_doc, true));
                newSequence->setName(sequence->name() + tr(" (Copy)"));
                newSequence->setDirection(Function::Forward);
                newSequence->setRunOrder(Function::SingleShot);
                m_showview->addSequence(newSequence, m_currentTrack);
            }
            else if (selectedFunc->type() == Function::AudioType)
            {
                /** 5.2) add audio to the new track */
                Audio *audio = qobject_cast<Audio*> (selectedFunc);
                m_showview->addAudio(audio, m_currentTrack);
            }
            else if (selectedFunc->type() == Function::RGBMatrixType)
            {
                /** 6.2) add RGBMatrix to the new track */
                RGBMatrix *rgbm = qobject_cast<RGBMatrix*> (selectedFunc);
                m_showview->addRGBMatrix(rgbm, m_currentTrack);
            }
            else if (selectedFunc->type() == Function::EFXType)
            {
                /** 7.2) add EFX to the new track */
                EFX *efx = qobject_cast<EFX*> (selectedFunc);
                m_showview->addEFX(efx, m_currentTrack);
            }
            else if (selectedFunc->type() == Function::VideoType)
            {
                /** 8.2) add video to the new track */
                Video *video = qobject_cast<Video*> (selectedFunc);
                m_showview->addVideo(video, m_currentTrack);
            }
        }
        m_doc->setModified();

        m_addSequenceAction->setEnabled(true);
        m_addAudioAction->setEnabled(true);
        m_addVideoAction->setEnabled(true);
        m_showview->activateTrack(m_currentTrack);
        m_deleteAction->setEnabled(true);
        m_showview->updateViewSize();
    }
}

void ShowManager::slotAddSequence()
{
    // Overlapping check
    if (checkOverlapping(m_showview->getTimeFromCursor(), 1000) == true)
    {
        QMessageBox::warning(this, tr("Overlapping error"), tr("Overlapping not allowed. Operation canceled."));
        return;
    }

    if (m_currentTrack->getSceneID() == Function::invalidId())
    {
        m_currentScene = new Scene(m_doc);
        m_currentScene->setVisible(false);

        if (m_doc->addFunction(m_currentScene))
            m_currentScene->setName(tr("Scene for %1 - Track %2").arg(m_show->name()).arg(m_currentTrack->id() + 1));
        m_currentTrack->setSceneID(m_currentScene->id());
    }

    Function* f = new Sequence(m_doc);
    Sequence *sequence = qobject_cast<Sequence*> (f);
    sequence->setBoundSceneID(m_currentScene->id());

    if (m_doc->addFunction(f) == true)
    {
        sequence->setRunOrder(Function::SingleShot);
        m_currentScene->setVisible(false);
        f->setName(QString("%1 %2").arg(tr("New Sequence")).arg(f->id()));
        showSceneEditor(m_currentScene);
        showRightEditor(f);
        m_showview->addSequence(sequence, m_currentTrack);
    }
}

void ShowManager::slotAddAudio()
{
    QString fn;

    /* Create a file open dialog */
    QFileDialog dialog(this);
    dialog.setWindowTitle(tr("Open Audio File"));
    dialog.setAcceptMode(QFileDialog::AcceptOpen);
    //dialog.selectFile(fileName());

    /* Append file filters to the dialog */
    QStringList extList = m_doc->audioPluginCache()->getSupportedFormats();

    QStringList filters;
    qDebug() << Q_FUNC_INFO << "Extensions: " << extList.join(" ");
    filters << tr("Audio Files (%1)").arg(extList.join(" "));
#if defined(WIN32) || defined(Q_OS_WIN)
    filters << tr("All Files (*.*)");
#else
    filters << tr("All Files (*)");
#endif
    dialog.setNameFilters(filters);

    /* Append useful URLs to the dialog */
    QList <QUrl> sidebar;
    sidebar.append(QUrl::fromLocalFile(QDir::homePath()));
    sidebar.append(QUrl::fromLocalFile(QDir::rootPath()));
    dialog.setSidebarUrls(sidebar);

    /* Get file name */
    if (dialog.exec() != QDialog::Accepted)
        return;

    fn = dialog.selectedFiles().first();
    if (fn.isEmpty() == true)
        return;

    Function* f = new Audio(m_doc);
    Audio *audio = qobject_cast<Audio*> (f);
    if (audio->setSourceFileName(fn) == false)
    {
        QMessageBox::warning(this, tr("Unsupported audio file"), tr("This audio file cannot be played with QLC+. Sorry."));
        delete f;
        return;
    }
    // Overlapping check
    if (checkOverlapping(m_showview->getTimeFromCursor(), audio->totalDuration()) == true)
    {
        QMessageBox::warning(this, tr("Overlapping error"), tr("Overlapping not allowed. Operation canceled."));
        delete f;
        return;
    }
    if (m_doc->addFunction(f) == true)
    {
        m_showview->addAudio(audio, m_currentTrack);
    }
}

void ShowManager::slotAddVideo()
{
    QString fn;

    /* Create a file open dialog */
    QFileDialog dialog(this);
    dialog.setWindowTitle(tr("Open Video File"));
    dialog.setAcceptMode(QFileDialog::AcceptOpen);
    //dialog.selectFile(fileName());

    /* Append file filters to the dialog */
    QStringList extList = Video::getVideoCapabilities();

    QStringList filters;
    qDebug() << Q_FUNC_INFO << "Extensions: " << extList.join(" ");
    filters << tr("Video Files (%1)").arg(extList.join(" "));
#if defined(WIN32) || defined(Q_OS_WIN)
    filters << tr("All Files (*.*)");
#else
    filters << tr("All Files (*)");
#endif
    dialog.setNameFilters(filters);

    /* Append useful URLs to the dialog */
    QList <QUrl> sidebar;
    sidebar.append(QUrl::fromLocalFile(QDir::homePath()));
    sidebar.append(QUrl::fromLocalFile(QDir::rootPath()));
    dialog.setSidebarUrls(sidebar);

    /* Get file name */
    if (dialog.exec() != QDialog::Accepted)
        return;

    fn = dialog.selectedFiles().first();
    if (fn.isEmpty() == true)
        return;

    Function* f = new Video(m_doc);
    Video *video = qobject_cast<Video*> (f);
    if (video->setSourceUrl(fn) == false)
    {
        QMessageBox::warning(this, tr("Unsupported video file"), tr("This video file cannot be played with QLC+. Sorry."));
        delete f;
        return;
    }
    // Overlapping check
    if (checkOverlapping(m_showview->getTimeFromCursor(), video->totalDuration()) == true)
    {
        QMessageBox::warning(this, tr("Overlapping error"), tr("Overlapping not allowed. Operation canceled."));
        delete f;
        return;
    }
    if (m_doc->addFunction(f) == true)
    {
        m_showview->addVideo(video, m_currentTrack);
    }
}

void ShowManager::slotCopy()
{
    QList<ShowItem *> selection = m_showview->getSelectedItems();
    if (selection.isEmpty() || m_show == NULL)
        return;

    m_clipBuffer.clear();
    foreach (ShowItem *item, selection)
    {
        Function *function = m_doc->function(item->functionID());
        if (function == NULL)
            continue;

        ClipRef ref;
        ref.functionID = function->id();
        ref.trackIndex = item->getTrackIndex();
        ref.start = item->getStartTime();
        ref.duration = item->getDuration();
        ref.color = item->showFunction()->color();
        m_clipBuffer.append(ref);
    }

    if (m_clipBuffer.isEmpty())
        return;

    m_clipBufferShowID = m_show->id();

    // a single clip is also stored as a Function copy, used when
    // it can't be pasted by sharing the original Function
    if (m_clipBuffer.count() == 1)
    {
        Function* function = m_doc->function(m_clipBuffer.first().functionID);
        if (function != NULL)
            m_doc->clipboard()->copyContent(m_show->id(), function);
    }
    m_pasteAction->setEnabled(true);
}

bool ShowManager::trackOverlaps(Track *track, quint32 startTime, quint32 duration) const
{
    if (track == NULL)
        return false;
    if (duration == 0)
        duration = 1;

    foreach (ShowFunction *sf, track->showFunctions())
    {
        quint32 fst = sf->startTime();
        quint32 fdur = sf->duration() == 0 ? 1 : sf->duration();
        if (startTime < fst + fdur && fst < startTime + duration)
            return true;
    }
    return false;
}

bool ShowManager::pasteClips()
{
    if (m_show == NULL)
        return true;

    const bool single = (m_clipBuffer.count() == 1);
    const quint32 cursorTime = m_showview->getTimeFromCursor();
    const QList<Track *> tracks = m_show->tracks();

    quint32 baseStart = UINT_MAX;
    foreach (const ClipRef &ref, m_clipBuffer)
        baseStart = qMin(baseStart, ref.start);

    struct Planned
    {
        Function *function;
        Track *track;
        quint32 start;
        ClipRef ref;
    };
    QList<Planned> plan;

    foreach (const ClipRef &ref, m_clipBuffer)
    {
        Function *f = m_doc->function(ref.functionID);
        if (f == NULL)
            continue; // the Function has been deleted in the meantime

        Track *track = NULL;
        if (single)
        {
            // sharing is only done inside the Show the clip comes from
            if (m_clipBufferShowID != m_show->id())
                return false;
            track = m_currentTrack;
        }
        else
        {
            if (m_clipBufferShowID != m_show->id() ||
                ref.trackIndex < 0 || ref.trackIndex >= tracks.count())
            {
                QMessageBox::warning(this, tr("Paste error"),
                    tr("Several items can only be pasted in the Show they were copied from. Operation canceled."));
                return true;
            }
            track = tracks.at(ref.trackIndex);
        }

        if (track == NULL)
            return single ? false : true;

        switch (f->type())
        {
            case Function::ChaserType:
            case Function::AudioType:
            case Function::RGBMatrixType:
            case Function::EFXType:
            case Function::VideoType:
            break;
            case Function::SequenceType:
            {
                Sequence *seq = qobject_cast<Sequence *>(f);
                if (seq == NULL || seq->boundSceneID() != track->getSceneID())
                {
                    if (single)
                        return false;
                    QMessageBox::warning(this, tr("Paste error"),
                        tr("Trying to paste on an incompatible Scene. Operation canceled."));
                    return true;
                }
            }
            break;
            default:
                if (single)
                    return false;
                QMessageBox::warning(this, tr("Paste error"),
                    tr("This kind of item can't be pasted. Operation canceled."));
                return true;
        }

        Planned p;
        p.function = f;
        p.track = track;
        p.start = single ? cursorTime : cursorTime + (ref.start - baseStart);
        p.ref = ref;
        plan.append(p);
    }

    if (plan.isEmpty())
    {
        if (single)
            return false;
        QMessageBox::warning(this, tr("Paste error"),
            tr("The copied items no longer exist. Operation canceled."));
        return true;
    }

    // all-or-nothing: check every position before touching the Show
    foreach (const Planned &p, plan)
    {
        quint32 dur = p.ref.duration != 0 ? p.ref.duration : p.function->totalDuration();
        if (trackOverlaps(p.track, p.start, dur))
        {
            QMessageBox::warning(this, tr("Paste error"),
                tr("Overlapping paste not allowed. Operation canceled."));
            return true;
        }
    }

    QList<ShowFunction *> created;
    foreach (const Planned &p, plan)
    {
        ShowFunction *sf = p.track->createShowFunction(p.function->id());
        sf->setStartTime(p.start);
        if (p.ref.duration != 0)
            sf->setDuration(p.ref.duration);
        if (p.ref.color.isValid())
            sf->setColor(p.ref.color);
        created.append(sf);

        switch (p.function->type())
        {
            case Function::ChaserType:
            case Function::SequenceType:
                m_showview->addSequence(qobject_cast<Chaser *>(p.function), p.track, sf);
            break;
            case Function::AudioType:
                m_showview->addAudio(qobject_cast<Audio *>(p.function), p.track, sf);
            break;
            case Function::RGBMatrixType:
                m_showview->addRGBMatrix(qobject_cast<RGBMatrix *>(p.function), p.track, sf);
            break;
            case Function::EFXType:
                m_showview->addEFX(qobject_cast<EFX *>(p.function), p.track, sf);
            break;
            case Function::VideoType:
                m_showview->addVideo(qobject_cast<Video *>(p.function), p.track, sf);
            break;
            default:
            break;
        }
    }

    m_showview->selectShowFunctions(created);
    m_showview->updateSharedCounts();
    m_showview->updateViewSize();

    if (created.count() > 1)
    {
        showSceneEditor(NULL);
        hideRightEditor();
        m_colorAction->setEnabled(false);
        m_lockAction->setEnabled(false);
        m_timingsAction->setEnabled(false);
    }
    m_copyAction->setEnabled(true);
    m_deleteAction->setEnabled(true);
    m_doc->setModified();
    return true;
}

void ShowManager::slotPaste()
{
    // Clips copied from this Show are pasted by sharing their Function
    if (m_clipBuffer.isEmpty() == false && pasteClips() == true)
        return;

    if (m_doc->clipboard()->hasFunction() == false)
        return;

    // Get the Function copy and add it to Doc
    Function* clipboardCopy = m_doc->clipboard()->getFunction();
    quint32 copyDuration = clipboardCopy->totalDuration();

    // Overlapping check
    if (checkOverlapping(m_showview->getTimeFromCursor(), copyDuration) == true)
    {
        QMessageBox::warning(this, tr("Paste error"), tr("Overlapping paste not allowed. Operation canceled."));
        return;
    }
    //qDebug() << "Check overlap... cursor time:" << cursorTime << "msec";

    if (clipboardCopy != NULL)
    {
        // copy the function again, to allow multiple copies of the same function
        Function* newCopy = clipboardCopy->createCopy(m_doc, false);
        if (newCopy == NULL)
            return;

        if (clipboardCopy->type() == Function::ChaserType)
        {
            Chaser *chaser = qobject_cast<Chaser*>(newCopy);

            if (m_doc->addFunction(newCopy) == false)
            {
                delete newCopy;
                return;
            }
            m_showview->addSequence(chaser, m_currentTrack);
        }
        else if (clipboardCopy->type() == Function::SequenceType)
        {
            Sequence *sequence = qobject_cast<Sequence*>(newCopy);

            if (m_currentScene == NULL)
            {
                // No scene on the current track -> copy it from source sequence
                Scene* clipboardCopyScene = qobject_cast<Scene*>(m_doc->function(sequence->boundSceneID()));
                if (clipboardCopyScene == NULL)
                {
                    delete newCopy;
                    return;
                }
                Scene* newScene = static_cast<Scene*>(clipboardCopyScene->createCopy(m_doc, true));
                if (newScene == NULL)
                {
                    delete newCopy;
                    return;
                }
                m_currentScene = newScene;
                m_currentTrack->setSceneID(m_currentScene->id());
            }
            else
            {
                // Verify the Chaser copy steps against the current Scene
                foreach (ChaserStep cs, sequence->steps())
                {
                    foreach (SceneValue scv, cs.values)
                    {
                        if (m_currentScene->checkValue(scv) == false)
                        {
                            QMessageBox::warning(this, tr("Paste error"), tr("Trying to paste on an incompatible Scene. Operation canceled."));
                            delete newCopy;
                            return;
                        }
                    }
                }
            }

            // Bind the sequence to the track Scene ID
            sequence->setBoundSceneID(m_currentScene->id());

            if (m_doc->addFunction(newCopy) == false)
            {
                delete newCopy;
                return;
            }
            Track *track = m_currentTrack;
            track = m_show->getTrackFromSceneID(m_currentScene->id());
            m_showview->addSequence(sequence, track);
        }
        else if (clipboardCopy->type() == Function::AudioType)
        {
            if (m_doc->addFunction(newCopy) == false)
            {
                delete newCopy;
                return;
            }
            Audio *audio = qobject_cast<Audio*>(newCopy);
            m_showview->addAudio(audio, m_currentTrack);
        }
        else if (clipboardCopy->type() == Function::RGBMatrixType)
        {
            if (m_doc->addFunction(newCopy) == false)
            {
                delete newCopy;
                return;
            }
            RGBMatrix *rgbm = qobject_cast<RGBMatrix*>(newCopy);
            m_showview->addRGBMatrix(rgbm, m_currentTrack);
        }
        else if (clipboardCopy->type() == Function::EFXType)
        {
            if (m_doc->addFunction(newCopy) == false)
            {
                delete newCopy;
                return;
            }
            EFX *efx = qobject_cast<EFX*>(newCopy);
            m_showview->addEFX(efx, m_currentTrack);
        }
        else if (clipboardCopy->type() == Function::VideoType)
        {
            if (m_doc->addFunction(newCopy) == false)
            {
                delete newCopy;
                return;
            }
            Video *video = qobject_cast<Video*>(newCopy);
            m_showview->addVideo(video, m_currentTrack);
        }
        else if (clipboardCopy->type() == Function::SceneType)
        {
            if (m_doc->addFunction(newCopy) == false)
            {
                delete newCopy;
                return;
            }
            m_currentScene = qobject_cast<Scene*>(newCopy);
            Track* newTrack = new Track(m_currentScene->id());
            newTrack->setName(m_currentScene->name());
            m_show->addTrack(newTrack);
            //showSceneEditor(m_currentScene);
            m_showview->addTrack(newTrack);
            m_addSequenceAction->setEnabled(true);
            m_addAudioAction->setEnabled(true);
            m_addVideoAction->setEnabled(true);
            m_showview->activateTrack(newTrack);
            m_deleteAction->setEnabled(true);
            m_showview->updateViewSize();
        }
    }
}

void ShowManager::slotDelete()
{
    QList<ShowItem *> selection = m_showview->getSelectedItems();
    if (selection.count() > 1)
    {
        QString msg = tr("Do you want to DELETE %1 items?").arg(selection.count());
        if (QMessageBox::question(this, tr("Delete Functions"), msg,
                                  QMessageBox::Yes, QMessageBox::No) != QMessageBox::Yes)
            return;

        hideRightEditor();
        showSceneEditor(NULL);
        m_showview->deleteShowItems(selection);
        m_doc->setModified();
        return;
    }

    // find out if we're deleting a show item or a track
    bool isTrack = true;
    ShowItem *selectedItem = m_showview->getSelectedItem();
    if (selectedItem != NULL)
        isTrack = false;

    // get the ID of the function to delete (invalidId if nothing was selected)
    quint32 deleteID = m_showview->deleteSelectedItem();
    if (deleteID != Function::invalidId())
    {
        if (isTrack == false)
        {
            if (m_currentTrack != NULL)
            {
                hideRightEditor();
                showSceneEditor(NULL);
                m_currentTrack->removeShowFunction(selectedItem->showFunction());
                m_showview->updateSharedCounts();
                m_doc->setModified();
            }
        }
        else
        {
            m_show->removeTrack(deleteID);
            m_doc->setModified();
            updateMultiTrackView();
        }
    }
}

int ShowManager::remoteSelectedCount() const
{
    return m_showview != NULL ? m_showview->getSelectedItems().count() : 0;
}

bool ShowManager::remoteIsPlaying() const
{
    return m_show != NULL && m_show->isRunning();
}

void ShowManager::remoteEdit(const QString &what, double arg)
{
    if (m_showview == NULL)
        return;

    if (what == "edit/copy")
        slotCopy();
    else if (what == "edit/paste")
        slotPaste();
    else if (what == "edit/delete")
        slotDelete();
    else if (what == "edit/selectall")
        slotSelectAll();
    else if (what == "edit/unique")
    {
        // only when exactly one shared clip is selected (the view is rebuilt)
        QList<ShowItem *> sel = m_showview->getSelectedItems();
        if (sel.count() == 1 && sel.first()->sharedCount() > 1)
            slotMakeUnique(sel.first());
    }
    else if (what == "show/play")
    {
        if (remoteIsPlaying() == false)
            slotStartPlayback();
    }
    else if (what == "show/stop")
        slotStopPlayback();
    else if (what == "show/toggle")
    {
        if (remoteIsPlaying())
            slotStopPlayback();
        else
            slotStartPlayback();
    }
    else if (what == "show/next" || what == "show/prev")
    {
        if (m_showsCombo == NULL || m_showsCombo->count() == 0)
            return;
        int idx = m_showsCombo->currentIndex() + (what == "show/next" ? 1 : -1);
        if (idx >= 0 && idx < m_showsCombo->count())
            m_showsCombo->setCurrentIndex(idx);
    }
    else if (what == "clip/nudge")
    {
        // move the selected clips in time by 'arg' milliseconds
        QList<ShowItem *> sel = m_showview->getSelectedItems();
        if (sel.isEmpty() || arg == 0.0 || arg > 3600000.0 || arg < -3600000.0)
            return;
        qint64 delta = qint64(arg);
        foreach (ShowItem *it, sel)
        {
            if (it->isLocked())
                continue;
            qint64 st = it->getStartTime();
            if (st + delta < 0)
                delta = -st; // nobody goes before the timeline start
        }
        if (delta == 0)
            return;
        foreach (ShowItem *it, sel)
        {
            if (it->isLocked())
                continue;
            quint32 ns = quint32(qint64(it->getStartTime()) + delta);
            it->setStartTime(ns);
            it->setPos(m_showview->getPositionFromTime(ns) + 2,
                       it->y());
        }
        m_showview->scene()->update();
        m_doc->setModified();
    }
}

void ShowManager::slotStopPlayback()
{
    m_playAction->setIcon(QIcon(":/player_play.png"));
    if (m_show != NULL && m_show->isRunning())
    {
        m_show->stop(functionParent());
        return;
    }
    m_showview->rewindCursor();
    m_timeLabel->setText("00:00:00.00");
}

void ShowManager::slotStartPlayback()
{
    if (m_showsCombo->count() == 0 || m_show == NULL)
        return;

    if (m_show->isRunning() == false)
    {
        cursorMovedDuringPause = false;
        m_show->start(m_doc->masterTimer(), functionParent(), m_showview->getTimeFromCursor());
        m_playAction->setIcon(QIcon(":/player_pause.png"));
    }
    else
    {
        if (m_show->isPaused())
        {
            m_playAction->setIcon(QIcon(":/player_pause.png"));
            if (cursorMovedDuringPause)
            {
                m_show->stop(functionParent());
                m_show->stopAndWait();
                cursorMovedDuringPause = false;
                m_show->start(m_doc->masterTimer(), functionParent(), m_showview->getTimeFromCursor());
            }
            else
            {
                m_show->setPause(false);
            }
        }
        else
        {
            m_playAction->setIcon(QIcon(":/player_play.png"));
            m_show->setPause(true);
        }
    }
}

void ShowManager::slotShowStopped()
{
    slotUpdateTime(m_showview->getTimeFromCursor());
}

/*********************************************************************
 * Reaper sync
 *********************************************************************/

#define SETTINGS_SYNC_ENABLED "reapersync/enabled"
#define SETTINGS_SYNC_PORT    "reapersync/port"
#define SETTINGS_SYNC_OFFSET  "reapersync/offsetms"

// If the Show position differs from REAPER's by more than this, the Show
// is repositioned. Below it, the Show just keeps running on its own clock
// (so a normal playback is never interrupted).
#define SYNC_DRIFT_THRESHOLD_MS 120
// Minimum delay between two repositionings, to stay calm while scrubbing
#define SYNC_MIN_RESTART_INTERVAL_MS 400

void ShowManager::slotSyncToggled(bool enable)
{
    QSettings settings;

    if (enable)
    {
        if (m_reaperSync == NULL)
        {
            m_reaperSync = new ReaperSync(this);
            connect(m_reaperSync, SIGNAL(transportPlay(quint32)),
                    this, SLOT(slotReaperPlay(quint32)));
            connect(m_reaperSync, SIGNAL(transportStop()),
                    this, SLOT(slotReaperStop()));
            connect(m_reaperSync, SIGNAL(position(quint32)),
                    this, SLOT(slotReaperPosition(quint32)));
        }

        int port = settings.value(SETTINGS_SYNC_PORT, 7700).toInt();
        if (port < 1 || port > 65535)
            port = 7700;

        if (m_reaperSync->start(quint16(port)) == false)
        {
            QMessageBox::warning(this, tr("Reaper Sync"),
                                 tr("Cannot listen on UDP port %1. Is another program using it?").arg(port));
            m_syncAction->blockSignals(true);
            m_syncAction->setChecked(false);
            m_syncAction->blockSignals(false);
            return;
        }
        settings.setValue(SETTINGS_SYNC_ENABLED, true);
        m_syncAction->setToolTip(tr("Reaper Sync active on UDP port %1").arg(port));
    }
    else
    {
        if (m_reaperSync != NULL)
            m_reaperSync->stop();
        settings.setValue(SETTINGS_SYNC_ENABLED, false);
        m_syncAction->setToolTip(tr("Follow REAPER transport and position (OSC)"));
    }
}

// Per-Show start position inside the REAPER timeline (ms), keyed by Show ID.
// Only Shows with such a value take part in the automatic Show selection.
#define SETTINGS_SYNC_START "reapersync/start/"

static QString syncFormatTime(quint32 ms)
{
    quint32 h = ms / 3600000;
    quint32 m = (ms / 60000) % 60;
    quint32 sec = (ms / 1000) % 60;
    quint32 milli = ms % 1000;
    return QString("%1%2:%3.%4")
            .arg(h > 0 ? QString("%1:").arg(h) : QString())
            .arg(h > 0 ? QString("%1").arg(m, 2, 10, QChar('0')) : QString("%1").arg(m))
            .arg(sec, 2, 10, QChar('0'))
            .arg(milli, 3, 10, QChar('0'));
}

/** Accepts "90", "1:30", "1:30.5", "0:01:30.250". Returns false if invalid */
static bool syncParseTime(const QString &text, quint32 *ms)
{
    QString t = text.trimmed().replace(',', '.');
    if (t.isEmpty())
        return false;

    QStringList parts = t.split(':');
    if (parts.count() > 3)
        return false;

    double total = 0;
    foreach (QString part, parts)
    {
        bool ok = false;
        double v = part.toDouble(&ok);
        if (ok == false || v < 0)
            return false;
        total = total * 60 + v;
    }
    if (total > 24 * 3600)
        return false;

    *ms = quint32(total * 1000.0 + 0.5);
    return true;
}

void ShowManager::slotSyncConfig()
{
    QSettings settings;

    QDialog dlg(this);
    dlg.setWindowTitle(tr("Reaper Sync"));
    QVBoxLayout *vbox = new QVBoxLayout(&dlg);

    QFormLayout *general = new QFormLayout();
    QSpinBox *portSpin = new QSpinBox(&dlg);
    portSpin->setRange(1024, 65535);
    portSpin->setValue(settings.value(SETTINGS_SYNC_PORT, 7700).toInt());
    general->addRow(tr("UDP port (same as in REAPER):"), portSpin);

    QSpinBox *offsetSpin = new QSpinBox(&dlg);
    offsetSpin->setRange(-2000, 2000);
    offsetSpin->setSingleStep(5);
    offsetSpin->setSuffix(" ms");
    offsetSpin->setValue(settings.value(SETTINGS_SYNC_OFFSET, 0).toInt());
    general->addRow(tr("Offset (positive = lights earlier):"), offsetSpin);
    vbox->addLayout(general);

    QLabel *help = new QLabel(tr("Start of each Show in the REAPER timeline "
                                 "(e.g. 3:25 or 0:03:25.500).\n"
                                 "Leave every field empty to always drive the displayed Show from 0:00.\n"
                                 "When filled in, the right Show is selected automatically."), &dlg);
    help->setWordWrap(true);
    vbox->addWidget(help);

    QFormLayout *showsLayout = new QFormLayout();
    QList<Function *> shows = m_doc->functionsByType(Function::ShowType);
    QList<QLineEdit *> edits;
    QList<quint32> ids;
    foreach (Function *f, shows)
    {
        QLineEdit *edit = new QLineEdit(&dlg);
        edit->setPlaceholderText(tr("not used"));
        QString key = QString(SETTINGS_SYNC_START) + QString::number(f->id());
        if (settings.contains(key))
            edit->setText(syncFormatTime(settings.value(key).toUInt()));
        showsLayout->addRow(f->name(), edit);
        edits << edit;
        ids << f->id();
    }
    vbox->addLayout(showsLayout);

    QDialogButtonBox *box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    connect(box, SIGNAL(accepted()), &dlg, SLOT(accept()));
    connect(box, SIGNAL(rejected()), &dlg, SLOT(reject()));
    vbox->addWidget(box);

    // keep asking until every filled-in time is valid
    while (true)
    {
        if (dlg.exec() != QDialog::Accepted)
            return;

        bool valid = true;
        for (int i = 0; i < edits.count(); i++)
        {
            quint32 ms;
            if (edits.at(i)->text().trimmed().isEmpty() == false &&
                syncParseTime(edits.at(i)->text(), &ms) == false)
            {
                valid = false;
                edits.at(i)->setFocus();
                QMessageBox::warning(&dlg, tr("Reaper Sync"),
                                     tr("Invalid time: %1").arg(edits.at(i)->text()));
                break;
            }
        }
        if (valid)
            break;
    }

    settings.setValue(SETTINGS_SYNC_PORT, portSpin->value());
    settings.setValue(SETTINGS_SYNC_OFFSET, offsetSpin->value());
    for (int i = 0; i < edits.count(); i++)
    {
        QString key = QString(SETTINGS_SYNC_START) + QString::number(ids.at(i));
        quint32 ms;
        if (syncParseTime(edits.at(i)->text(), &ms))
            settings.setValue(key, ms);
        else
            settings.remove(key);
    }

    // apply the new port right away if sync is active
    if (m_syncAction->isChecked())
    {
        m_syncAction->setChecked(false);
        m_syncAction->setChecked(true);
    }
}

quint32 ShowManager::syncApplyOffset(quint32 ms) const
{
    QSettings settings;
    qint64 v = qint64(ms) + settings.value(SETTINGS_SYNC_OFFSET, 0).toInt();
    return v < 0 ? 0 : quint32(v);
}

bool ShowManager::syncResolve(quint32 reaperMs, Show **show, quint32 *localMs) const
{
    QSettings settings;
    quint32 t = syncApplyOffset(reaperMs);

    Show *best = NULL;
    quint32 bestStart = 0;
    bool anyConfigured = false;

    foreach (Function *f, m_doc->functionsByType(Function::ShowType))
    {
        QString key = QString(SETTINGS_SYNC_START) + QString::number(f->id());
        if (settings.contains(key) == false)
            continue;

        anyConfigured = true;
        quint32 start = settings.value(key).toUInt();
        if (start <= t && (best == NULL || start >= bestStart))
        {
            best = qobject_cast<Show *>(f);
            bestStart = start;
        }
    }

    if (anyConfigured == false)
    {
        // single-Show mode: drive the displayed Show from 0:00
        if (m_show == NULL)
            return false;
        *show = m_show;
        *localMs = t;
        return true;
    }

    if (best == NULL)
        return false;

    *show = best;
    *localMs = t - bestStart;
    return true;
}

bool ShowManager::syncSelectShow(Show *show)
{
    if (show == NULL)
        return false;
    if (show == m_show)
        return true;

    int idx = m_showsCombo->findData(QVariant(show->id()));
    if (idx < 0)
        return false;

    if (m_show != NULL)
    {
        if (m_show->isRunning())
        {
            m_show->stop(functionParent());
            m_show->stopAndWait();
        }
        // a late "finished" or "stopped" notice of the previous Show must
        // never act on the new one
        disconnect(m_show, SIGNAL(timeChanged(quint32)), this, SLOT(slotUpdateTimeAndCursor(quint32)));
        disconnect(m_show, SIGNAL(showFinished()), this, SLOT(slotStopPlayback()));
        disconnect(m_show, SIGNAL(stopped(quint32)), this, SLOT(slotShowStopped()));
    }

    m_playAction->setIcon(QIcon(":/player_play.png"));
    m_showsCombo->setCurrentIndex(idx);
    return m_show == show;
}

void ShowManager::syncStartShowAt(Show *show, quint32 ms)
{
    if (show == NULL)
        return;

    if (show != m_show && m_show != NULL && m_show->isRunning())
    {
        m_show->stop(functionParent());
        m_show->stopAndWait();
    }

    if (show->isRunning())
    {
        show->stop(functionParent());
        show->stopAndWait();
    }

    // start the lights first, then update the screen: switching the displayed
    // Show rebuilds the timeline view, which must never delay the lights
    cursorMovedDuringPause = false;
    show->start(m_doc->masterTimer(), functionParent(), ms);
    m_syncLastRestart.restart();

    if (show != m_show)
        syncSelectShow(show);

    m_playAction->setIcon(QIcon(":/player_pause.png"));
}

void ShowManager::slotReaperPlay(quint32 ms)
{
    Show *show = NULL;
    quint32 local = 0;
    if (syncResolve(ms, &show, &local) == false)
        return;

    if (local < show->totalDuration())
        syncStartShowAt(show, local);
}

void ShowManager::slotReaperStop()
{
    if (m_show != NULL && m_show->isRunning())
    {
        m_show->stop(functionParent());
        m_playAction->setIcon(QIcon(":/player_play.png"));
    }
}

void ShowManager::slotReaperPosition(quint32 ms)
{
    if (m_reaperSync == NULL)
        return;

    Show *show = NULL;
    quint32 local = 0;
    bool playing = m_reaperSync->isPlaying();

    if (syncResolve(ms, &show, &local) == false)
    {
        // before the first Show: nothing must be playing
        if (playing && m_show != NULL && m_show->isRunning())
            slotReaperStop();
        return;
    }

    if (show != m_show)
    {
        // REAPER entered another song
        if (playing)
        {
            if (local < show->totalDuration())
                syncStartShowAt(show, local);
            else if (m_show != NULL && m_show->isRunning())
                slotReaperStop();
        }
        else if (syncSelectShow(show))
            m_showview->moveCursor(local);
        return;
    }

    if (m_show->isRunning() == false)
    {
        if (playing)
        {
            // REAPER plays but the show is not running (e.g. the play
            // message was missed): join in. Never when the position is past
            // the end of the Show (it would stop immediately and be
            // restarted at every message), and never faster than once a second
            if (local < m_show->totalDuration() &&
                (m_syncLastRestart.isValid() == false ||
                 m_syncLastRestart.elapsed() > 1000))
                syncStartShowAt(m_show, local);
        }
        else
        {
            // keep the cursor aligned, so that a manual Play starts at the
            // same place as REAPER
            m_showview->moveCursor(local);
        }
        return;
    }

    if (playing == false)
        return;

    quint32 current = m_showview->getTimeFromCursor();
    quint32 diff = current > local ? current - local : local - current;

    if (diff > SYNC_DRIFT_THRESHOLD_MS && local < m_show->totalDuration() &&
        (m_syncLastRestart.isValid() == false ||
         m_syncLastRestart.elapsed() > SYNC_MIN_RESTART_INTERVAL_MS))
    {
        syncStartShowAt(m_show, local);
    }
}

void ShowManager::slotTimeDivisionTypeChanged(int idx)
{
    QVariant var = m_timeDivisionCombo->itemData(idx);
    if (var.isValid())
    {
        m_showview->setHeaderType((Show::TimeDivision)var.toInt());
        if (idx > 0)
            m_bpmField->setEnabled(true);
        else
            m_bpmField->setEnabled(false);
        if (m_show != NULL)
            m_show->setTimeDivision((Show::TimeDivision)var.toInt(), m_bpmField->value());
    }
}

void ShowManager::slotBPMValueChanged(int value)
{
    m_showview->setBPMValue(value);
    QVariant var = m_timeDivisionCombo->itemData(m_timeDivisionCombo->currentIndex());
    if (var.isValid() && m_show != NULL)
        m_show->setTimeDivision((Show::TimeDivision)var.toInt(), m_bpmField->value());
}

void ShowManager::slotViewClicked(QMouseEvent *event)
{
    Q_UNUSED(event)
    //qDebug() << Q_FUNC_INFO << "View clicked at pos: " << event->pos().x() << event->pos().y();
    showSceneEditor(NULL);
    hideRightEditor();
    m_colorAction->setEnabled(false);
    m_lockAction->setIcon(QIcon(":/lock.png"));
    m_lockAction->setEnabled(false);
    m_timingsAction->setEnabled(false);
    if (m_show != NULL && m_show->getTracksCount() == 0)
        m_deleteAction->setEnabled(false);
}

void ShowManager::slotSelectAll()
{
    if (m_show == NULL)
        return;

    m_showview->selectAllItems();
    int count = m_showview->getSelectedItems().count();
    if (count == 0)
        return;

    if (count > 1)
    {
        showSceneEditor(NULL);
        hideRightEditor();
        m_colorAction->setEnabled(false);
        m_lockAction->setEnabled(false);
        m_timingsAction->setEnabled(false);
    }
    m_copyAction->setEnabled(true);
    m_deleteAction->setEnabled(true);
}

void ShowManager::slotRubberBandSelected()
{
    QList<ShowItem *> selection = m_showview->getSelectedItems();
    if (selection.isEmpty())
    {
        slotViewClicked(NULL);
        return;
    }
    if (selection.count() == 1)
    {
        slotShowItemMoved(selection.first(), selection.first()->getStartTime(), false);
        return;
    }

    showSceneEditor(NULL);
    hideRightEditor();
    m_colorAction->setEnabled(false);
    m_lockAction->setEnabled(false);
    m_timingsAction->setEnabled(false);
    m_copyAction->setEnabled(true);
    m_deleteAction->setEnabled(true);
    m_showview->setFocus();
}

void ShowManager::slotMakeUnique(ShowItem *item)
{
    if (item == NULL || m_show == NULL)
        return;

    ShowFunction *sf = item->showFunction();
    Function *f = m_doc->function(item->functionID());
    if (sf == NULL || f == NULL)
        return;

    Function *copy = f->createCopy(m_doc, true);
    if (copy == NULL)
        return;
    copy->setName(tr("Copy of %1").arg(f->name()));

    sf->setFunctionID(copy->id());
    m_doc->setModified();

    // rebuild the view, so that the item is bound to its own Function
    hideRightEditor();
    showSceneEditor(NULL);
    updateMultiTrackView();
}

void ShowManager::slotShowItemMoved(ShowItem *item, quint32 time, bool moved)
{
    if (item == NULL)
        return;

    // Multiple selection (or last item deselected with Ctrl+click):
    // no editor is shown, items have only been moved
    QList<ShowItem *> selection = m_showview->getSelectedItems();
    if (selection.isEmpty())
    {
        slotViewClicked(NULL);
        return;
    }
    if (selection.count() > 1)
    {
        showSceneEditor(NULL);
        hideRightEditor();
        m_colorAction->setEnabled(false);
        m_lockAction->setEnabled(false);
        m_timingsAction->setEnabled(false);
        m_copyAction->setEnabled(true);
        m_deleteAction->setEnabled(true);
        if (moved == true)
            m_doc->setModified();
        return;
    }

    // Ctrl+click on an item that has just been deselected: the remaining
    // selected item is the one to work with
    if (item->isSelected() == false)
    {
        item = selection.first();
        time = item->getStartTime();
        moved = false;
    }

    quint32 fid = item->functionID();
    Function *f = m_doc->function(fid);
    if (f == NULL)
        return;

    Sequence *sequence = NULL;

    if (f->type() == Function::SequenceType)
        sequence = qobject_cast<Sequence*>(f);

    if (sequence != NULL)
    {
        quint32 sceneID = sequence->boundSceneID();
        Function *sf = m_doc->function(sceneID);

        if (sf == NULL)
        {
            // The bound Scene no longer exists. Invalidate the Sequence
            sequence->setBoundSceneID(Function::invalidId());
        }
        else
        {
            Scene *boundScene = qobject_cast<Scene*>(sf);

            // if the clicked item represents another Sequence,
            // destroy the Scene editor cause they might share
            // the same bound Scene and Scene values might be overwritten
            if (fid != m_editorFunctionID)
                showSceneEditor(NULL);

            if (boundScene != m_currentScene || m_sceneEditor == NULL)
            {
                m_currentScene = boundScene;
                showSceneEditor(m_currentScene);
            }

            /* activate the new track */
            m_currentTrack = m_show->getTrackFromSceneID(sceneID);
            m_showview->activateTrack(m_currentTrack);
            showRightEditor(f);

            if (m_currentEditor != NULL)
            {
                ChaserEditor *editor = qobject_cast<ChaserEditor*>(m_currentEditor);
                editor->selectStepAtTime(time - item->getStartTime());
            }
        }
    }
    else
    {
        Track *track = m_show->tracks().at(item->getTrackIndex());
        m_showview->activateTrack(track);
        m_currentTrack = track;
        m_currentScene = NULL;
        showSceneEditor(NULL);
        showRightEditor(f);
    }

    m_copyAction->setEnabled(true);
    m_deleteAction->setEnabled(true);
    m_colorAction->setEnabled(true);
    m_lockAction->setEnabled(true);
    if (item->isLocked() == false)
        m_lockAction->setIcon(QIcon(":/lock.png"));
    else
        m_lockAction->setIcon(QIcon(":/unlock.png"));
    m_timingsAction->setEnabled(true);

    // keep the keyboard on the timeline, so that Ctrl+C, Ctrl+V, Delete
    // and Ctrl+A act on the clips and not on the editor fields
    m_showview->setFocus();

    if (moved == true)
        m_doc->setModified();
}

void ShowManager::slotUpdateTimeAndCursor(quint32 msec_time)
{
    //qDebug() << Q_FUNC_INFO << "time: " << msec_time;
    slotUpdateTime(msec_time);
    m_showview->moveCursor(msec_time);
}

void ShowManager::slotUpdateTime(quint32 msec_time)
{
    uint h, m, s;

    h = msec_time / MS_PER_HOUR;
    msec_time -= (h * MS_PER_HOUR);

    m = msec_time / MS_PER_MINUTE;
    msec_time -= (m * MS_PER_MINUTE);

    s = msec_time / MS_PER_SECOND;
    msec_time -= (s * MS_PER_SECOND);

    QString str;
    if (m_show && m_show->isRunning())
    {
        str = QString("%1:%2:%3.%4").arg(h, 2, 10, QChar('0')).arg(m, 2, 10, QChar('0'))
              .arg(s, 2, 10, QChar('0')).arg(msec_time / 100, 1, 10, QChar('0'));
    }
    else
        str = QString("%1:%2:%3.%4").arg(h, 2, 10, QChar('0')).arg(m, 2, 10, QChar('0'))
              .arg(s, 2, 10, QChar('0')).arg(msec_time / 10, 2, 10, QChar('0'));

    m_timeLabel->setText(str);

    if (m_show != NULL && m_show->isPaused())
        cursorMovedDuringPause = true;
}

void ShowManager::slotTrackClicked(Track *track)
{
    m_currentTrack = track;
    if (track->getSceneID() == Function::invalidId())
        m_currentScene = NULL;
    else
    {
        Function *f = m_doc->function(track->getSceneID());
        if (f != NULL)
            m_currentScene = qobject_cast<Scene*>(f);
    }
    m_deleteAction->setEnabled(true);
    m_copyAction->setEnabled(true);
}

void ShowManager::slotTrackDoubleClicked(Track *track)
{
    bool ok;
    QString currentName = track->name();
    QString newTrackName = QInputDialog::getText(this, tr("Track name setup"),
                                         tr("Track name:"), QLineEdit::Normal,
                                         currentName, &ok);

    if (ok == true && newTrackName.isEmpty() == false)
    {
        track->setName(newTrackName);
        int idx = m_show->getAttributeIndex(track->name());
        m_show->renameAttribute(idx, track->name());
    }
}

void ShowManager::slotTrackMoved(Track *track, int direction)
{
    if (m_show != NULL)
        m_show->moveTrack(track, direction);
    updateMultiTrackView();
    m_doc->setModified();
}

void ShowManager::slotTrackDelete(Track *track)
{
    if (track == NULL)
        return;

    quint32 deleteID = m_showview->deleteSelectedItem();
    if (deleteID != Function::invalidId())
    {
        m_show->removeTrack(deleteID);
        m_doc->setModified();
        updateMultiTrackView();
    }
}

void ShowManager::slotChangeColor()
{
    ShowItem *item = m_showview->getSelectedItem();
    if (item != NULL)
    {
        QColor color = item->getColor();

        color = QColorDialog::getColor(color);
        if (!color.isValid())
            return;
        item->setColor(color);
        return;
    }
}

void ShowManager::slotChangeLock()
{
    ShowItem *item = m_showview->getSelectedItem();
    if (item != NULL)
    {
        if (item->isLocked() == false)
            m_lockAction->setIcon(QIcon(":/unlock.png"));
        else
            m_lockAction->setIcon(QIcon(":/lock.png"));
        item->setLocked(!item->isLocked());
    }
}

void ShowManager::slotShowTimingsTool()
{
    ShowItem *item = m_showview->getSelectedItem();

    if (item == NULL)
        return;

    TimingsTool *tt = new TimingsTool(item, this);

    Function *func = m_doc->function(item->functionID());
    if (func != NULL)
    {
        if (func->type() == Function::AudioType)
            tt->showDurationControls(false);
        if (func->type() == Function::RGBMatrixType || func->type() == Function::EFXType)
            tt->showDurationOptions(true);
    }

    connect(tt, SIGNAL(startTimeChanged(ShowItem*,int)),
            this, SLOT(slotShowItemStartTimeChanged(ShowItem*,int)));
    connect(tt, SIGNAL(durationChanged(ShowItem*,int,bool)),
            this, SLOT(slotShowItemDurationChanged(ShowItem*,int,bool)));
    tt->show();
}

void ShowManager::slotShowItemStartTimeChanged(ShowItem *item, int msec)
{
    if (item == NULL)
        return;

    if (item->isLocked() == false)
    {
        item->setStartTime(msec);
        item->setPos(m_showview->getPositionFromTime(msec), item->y());
        m_doc->setModified();
    }
}

void ShowManager::slotShowItemDurationChanged(ShowItem *item, int msec, bool stretch)
{
    if (item == NULL)
        return;

    item->setDuration(msec, stretch);
    m_doc->setModified();
}

void ShowManager::slotToggleSnapToGrid(bool enable)
{
    m_showview->setSnapToGrid(enable);
}

void ShowManager::slotChangeSize(int width, int height)
{
    if (m_showview != NULL)
        m_showview->setViewSize(width, height);
}

void ShowManager::slotStepSelectionChanged(int index)
{
    SequenceItem *seqItem = qobject_cast<SequenceItem*>(m_showview->getSelectedItem());
    if (seqItem != NULL)
        seqItem->setSelectedStep(index);
}

void ShowManager::slotDocClearing()
{
    m_clipBuffer.clear();
    m_showsCombo->clear();

    if (m_showview != NULL)
        m_showview->resetView();

    if (m_currentEditor != NULL)
    {
        m_vsplitter->widget(1)->layout()->removeWidget(m_currentEditor);
        delete m_currentEditor;
        m_currentEditor = NULL;
    }
    m_vsplitter->widget(1)->hide();

    if (m_sceneEditor != NULL)
    {
        emit functionManagerActive(false);
        m_splitter->widget(1)->layout()->removeWidget(m_sceneEditor);
        delete m_sceneEditor;
        m_sceneEditor = NULL;
    }
    m_splitter->widget(1)->hide();

    m_addTrackAction->setEnabled(false);
    m_addSequenceAction->setEnabled(false);
    m_addAudioAction->setEnabled(false);
    m_addVideoAction->setEnabled(false);
    m_copyAction->setEnabled(false);
    m_deleteAction->setEnabled(false);
    m_colorAction->setEnabled(false);
    m_timeLabel->setText("00:00:00.00");
}

void ShowManager::slotDocLoaded()
{
    m_show = NULL;
    m_currentScene = NULL;
    m_currentTrack = NULL;
    updateShowsCombo();
}

void ShowManager::slotFunctionRemoved(quint32 id)
{
    if (m_showsCombo->count() == 0)
        return;

    // check if ID is a Show
    for (int i = 0; i < m_showsCombo->count(); i++)
    {
        quint32 showID = m_showsCombo->itemData(i).toUInt();
        if (showID == id)
        {
            m_showsCombo->blockSignals(true);
            m_showsCombo->removeItem(i);

            if (i == m_selectedShowIndex)
            {
                m_show = NULL;
                m_selectedShowIndex = -1;
                updateMultiTrackView();
            }
            m_showsCombo->blockSignals(false);
            return;
        }
    }

    foreach (Function *function, m_doc->functionsByType(Function::ShowType))
    {
        Show *show = qobject_cast<Show*>(function);
        foreach (Track *track, show->tracks())
        {
            foreach (ShowFunction *sf, track->showFunctions())
            {
                if (sf->functionID() == id)
                    m_showview->deleteShowItem(track, sf);
            }

            // check if the Function being removed is a Scene bound to a Track
            if (track->getSceneID() == id)
                track->setSceneID(Function::invalidId());
        }
    }

    if (m_currentScene != NULL && m_currentScene->id() == id)
        m_currentScene = NULL;

    //if (isVisible())
    //    updateMultiTrackView();
}

void ShowManager::updateMultiTrackView()
{
    qDebug() << "[ShowManager] updateMultiTrackView...";
    m_showview->resetView();

    /* first of all get the ID of the selected Show */
    int idx = m_showsCombo->currentIndex();
    if (idx == -1)
        return;
    quint32 showID = m_showsCombo->itemData(idx).toUInt();

    m_show = qobject_cast<Show *>(m_doc->function(showID));
    if (m_show == NULL)
    {
        qDebug() << Q_FUNC_INFO << "Invalid show!";
        return;
    }

    // disconnect BPM field and update the view manually, to
    // prevent m_show time division override
    disconnect(m_bpmField, SIGNAL(valueChanged(int)), this, SLOT(slotBPMValueChanged(int)));

    m_bpmField->setValue(m_show->timeDivisionBPM());
    m_showview->setBPMValue(m_show->timeDivisionBPM());
    int tIdx = m_timeDivisionCombo->findData(QVariant(m_show->timeDivisionType()));
    m_timeDivisionCombo->setCurrentIndex(tIdx);

    connect(m_bpmField, SIGNAL(valueChanged(int)), this, SLOT(slotBPMValueChanged(int)));
    connect(m_show, SIGNAL(timeChanged(quint32)), this, SLOT(slotUpdateTimeAndCursor(quint32)), Qt::UniqueConnection);
    connect(m_show, SIGNAL(showFinished()), this, SLOT(slotStopPlayback()), Qt::UniqueConnection);
    connect(m_show, SIGNAL(stopped(quint32)), this, SLOT(slotShowStopped()), Qt::UniqueConnection);

    Track *firstTrack = NULL;

    foreach (Track *track, m_show->tracks())
    {
        if (firstTrack == NULL)
            firstTrack = track;

        quint32 boundSceneID = track->getSceneID();
        if (boundSceneID != Function::invalidId())
        {
            Function *f = m_doc->function(boundSceneID);
            if (f == NULL || f->type() != Function::SceneType)
                track->setSceneID(Function::invalidId());
        }

        m_showview->addTrack(track);

        foreach (ShowFunction *sf, track->showFunctions())
        {
            Function *fn = m_doc->function(sf->functionID());
            if (fn != NULL)
            {
                if (fn->type() == Function::ChaserType)
                {
                    Chaser *chaser = qobject_cast<Chaser*>(fn);
                    m_showview->addSequence(chaser, track, sf);
                }
                else if (fn->type() == Function::SequenceType)
                {
                    Sequence *sequence = qobject_cast<Sequence*>(fn);
                    m_showview->addSequence(sequence, track, sf);
                }
                else if (fn->type() == Function::AudioType)
                {
                    Audio *audio = qobject_cast<Audio*>(fn);
                    m_showview->addAudio(audio, track, sf);
                }
                else if (fn->type() == Function::RGBMatrixType)
                {
                    RGBMatrix *rgbm = qobject_cast<RGBMatrix*>(fn);
                    m_showview->addRGBMatrix(rgbm, track, sf);
                }
                else if (fn->type() == Function::EFXType)
                {
                    EFX *efx = qobject_cast<EFX*>(fn);
                    m_showview->addEFX(efx, track, sf);
                }
                else if (fn->type() == Function::VideoType)
                {
                    Video *video = qobject_cast<Video*>(fn);
                    m_showview->addVideo(video, track, sf);
                }
            }
        }
    }
    m_showview->updateSharedCounts();

    /** Set first track active */
    if (firstTrack != NULL)
    {
        m_currentTrack = firstTrack;
        if (m_currentTrack->getSceneID() != Function::invalidId())
            m_currentScene = qobject_cast<Scene*>(m_doc->function(m_currentTrack->getSceneID()));
        m_showview->activateTrack(m_currentTrack);
        m_copyAction->setEnabled(true);
        m_addSequenceAction->setEnabled(true);
        m_addAudioAction->setEnabled(true);
        m_addVideoAction->setEnabled(true);
    }
    else
    {
        m_addSequenceAction->setEnabled(false);
        m_addAudioAction->setEnabled(false);
        m_addVideoAction->setEnabled(false);
        m_currentScene = NULL;
        showSceneEditor(NULL);
    }
    if (m_doc->clipboard()->hasFunction())
        m_pasteAction->setEnabled(true);
    m_showview->updateViewSize();
}

bool ShowManager::checkOverlapping(quint32 startTime, quint32 duration)
{
    if (m_currentTrack == NULL)
        return false;

    foreach (ShowFunction *sf, m_currentTrack->showFunctions())
    {
        Function *func = m_doc->function(sf->functionID());
        if (func != NULL)
        {
            quint32 fst = sf->startTime();
            if ((startTime >= fst && startTime <= fst + sf->duration()) ||
                (fst >= startTime && fst <= startTime + duration))
            {
                return true;
            }
        }
    }

    return false;
}

void ShowManager::showEvent(QShowEvent* ev)
{
    qDebug() << Q_FUNC_INFO;
    emit functionManagerActive(true);
    QWidget::showEvent(ev);
    m_showview->show();
    m_showview->horizontalScrollBar()->setSliderPosition(0);
    m_showview->verticalScrollBar()->setSliderPosition(0);
    updateShowsCombo();
}

void ShowManager::hideEvent(QHideEvent* ev)
{
    qDebug() << Q_FUNC_INFO;
    emit functionManagerActive(false);
    QWidget::hideEvent(ev);

    if (m_currentEditor != NULL)
    {
        m_vsplitter->widget(1)->layout()->removeWidget(m_currentEditor);
        m_vsplitter->widget(1)->hide();
        delete m_currentEditor;
        m_currentEditor = NULL;
        m_editorFunctionID = Function::invalidId();
    }

    if (m_sceneEditor != NULL)
    {
        m_splitter->widget(1)->layout()->removeWidget(m_sceneEditor);
        m_splitter->widget(1)->hide();
        delete m_sceneEditor;
        m_sceneEditor = NULL;
    }

    ShowItem *item = m_showview->getSelectedItem();
    if (item != NULL)
        item->setSelected(false);
}

FunctionParent ShowManager::functionParent() const
{
    return FunctionParent::master();
}
