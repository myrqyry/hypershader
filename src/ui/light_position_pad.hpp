#pragma once
#include <QWidget>
#include <QPainter>
#include <QMouseEvent>
#include <QKeyEvent>
#include <functional>
#include <algorithm>
#include <cmath>

// Screen-space light coordinates. The central third represents the image;
// the remaining area preserves the shader's authored off-frame range.
class LightPositionPad final : public QWidget {
public:
    using Commit=std::function<void(double,double)>;
    LightPositionPad(double x,double y,Commit commit,QWidget *parent=nullptr)
        : QWidget(parent),point(bound(x),bound(y)),write(std::move(commit)){
        setObjectName("hsLightPositionPad");
        setAccessibleName("Key light position");
        setAccessibleDescription("Drag and release to position the key light, or use the arrow keys.");
        setToolTip("Drag the key light. The inner rectangle is the image; lights can be outside it.");
        setFocusPolicy(Qt::StrongFocus);
        setCursor(Qt::CrossCursor);
        setFixedHeight(144);
        setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
    }
    bool dragging() const {return held;}
    void setPosition(double x,double y){if(held)return;point={bound(x),bound(y)};update();}
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
        const auto r=QRectF(rect()).adjusted(8,8,-8,-8);
        const auto frame=QRectF(r.left()+r.width()/3,r.top()+r.height()/3,r.width()/3,r.height()/3);
        p.setPen(QPen(palette().color(QPalette::Mid),1));p.setBrush(palette().base());p.drawRoundedRect(r,6,6);
        p.setBrush(palette().alternateBase());p.drawRoundedRect(frame,3,3);
        p.setPen(QPen(palette().color(QPalette::Mid),1,Qt::DashLine));
        p.drawLine(QPointF(frame.center().x(),frame.top()),QPointF(frame.center().x(),frame.bottom()));
        p.drawLine(QPointF(frame.left(),frame.center().y()),QPointF(frame.right(),frame.center().y()));
        const auto marker=QPointF(r.left()+(point.x()+1)/3*r.width(),r.top()+(point.y()+1)/3*r.height());
        p.setPen(QPen(palette().color(QPalette::Highlight),1.5));
        p.drawLine(marker,frame.center());p.setBrush(palette().highlight());p.drawEllipse(marker,6,6);
        p.setPen(palette().color(QPalette::Text));p.drawText(r.adjusted(5,3,-5,-3),Qt::AlignTop|Qt::AlignLeft,
            QString("X %1   Y %2").arg(point.x(),0,'f',2).arg(point.y(),0,'f',2));
    }
    void mousePressEvent(QMouseEvent *e) override {
        if(e->button()!=Qt::LeftButton)return;
        held=true;moveTo(e->position());e->accept();
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if(held)moveTo(e->position());
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if(!held||e->button()!=Qt::LeftButton)return;
        moveTo(e->position());held=false;write(point.x(),point.y());e->accept();
    }
    void keyPressEvent(QKeyEvent *e) override {
        auto next=point;
        const double step=(e->modifiers()&Qt::ShiftModifier)?.1:.01;
        switch(e->key()){
        case Qt::Key_Left:next.rx()-=step;break;
        case Qt::Key_Right:next.rx()+=step;break;
        case Qt::Key_Up:next.ry()-=step;break;
        case Qt::Key_Down:next.ry()+=step;break;
        default:QWidget::keyPressEvent(e);return;
        }
        point={bound(next.x()),bound(next.y())};update();write(point.x(),point.y());e->accept();
    }
private:
    QPointF point;Commit write;bool held=false;
    static double bound(double v){return std::isfinite(v)?std::clamp(v,-1.,2.):.5;}
    void moveTo(QPointF pos){
        const auto r=QRectF(rect()).adjusted(8,8,-8,-8);
        if(r.width()<=0||r.height()<=0)return;
        point={bound(std::round(((pos.x()-r.left())/r.width()*3-1)*100)/100),
               bound(std::round(((pos.y()-r.top())/r.height()*3-1)*100)/100)};update();
    }
};
