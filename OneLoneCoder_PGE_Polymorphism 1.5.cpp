/*
	OneLoneCoder_PGE_Polymorphism 1.5
	Merged functionality from:
	- OneLoneCoder_PGE_Polymorphism 1.1.cpp (modern structure with TransformedView/shared_ptr)
	- OneLoneCoder_PGE_Polymorphism (1.0) 1.4.cpp (save/load hotkeys and UX hints)
*/

#define OLC_PGE_APPLICATION
#include "olcPixelGameEngine.h"

#define OLC_PGEX_TRANSFORMEDVIEW
#include "olcPGEX_TransformedView.h"

#include "olcUTIL_DataFile.h"

#include <memory>
#include <vector>
#include <string>

struct sShape;

struct sNode
{
	std::weak_ptr<sShape> parent;
	olc::vf2d pos;
};

struct sShape : public std::enable_shared_from_this<sShape>
{
	std::vector<sNode> vecNodes;
	uint32_t nMaxNodes = 0;
	olc::Pixel col = olc::GREEN;

	virtual void DrawYourself(olc::TransformedView* tv) = 0;

	sNode* GetNextNode(const olc::vf2d& p)
	{
		if (vecNodes.size() == nMaxNodes)
			return nullptr;

		sNode n;
		n.parent = shared_from_this();
		n.pos = p;
		vecNodes.push_back(n);
		return &vecNodes.back();
	}

	sNode* HitNode(olc::vf2d& p)
	{
		for (auto& n : vecNodes)
			if ((p - n.pos).mag() < 0.01f)
				return &n;
		return nullptr;
	}

	void DrawNodes(olc::TransformedView* tv)
	{
		for (auto& n : vecNodes)
			tv->FillCircle(n.pos, tv->ScaleToWorld({ 2.0f, 2.0f }).x, olc::RED);
	}

	void Save(olc::utils::datafile& df)
	{
		df["node_count"].SetInt((int)vecNodes.size());
		for (int i = 0; i < (int)vecNodes.size(); i++)
		{
			df.GetIndexedProperty("node", i).SetReal(vecNodes[i].pos.x, 0);
			df.GetIndexedProperty("node", i).SetReal(vecNodes[i].pos.y, 1);
		}
		CustomSave(df["custom"]);
	}

	void Load(olc::utils::datafile& df)
	{
		vecNodes.clear();
		int nNodes = df["node_count"].GetInt();
		for (int i = 0; i < nNodes; i++)
		{
			if (df.GetIndexedProperty("node", i).GetValueCount() == 2)
			{
				olc::vf2d vNode;
				vNode.x = df.GetIndexedProperty("node", i).GetReal(0);
				vNode.y = df.GetIndexedProperty("node", i).GetReal(1);
				vecNodes.push_back({ shared_from_this(), vNode });
			}
		}
		col = olc::WHITE;
		CustomLoad(df["custom"]);
	}

protected:
	virtual void CustomSave(olc::utils::datafile& df) = 0;
	virtual void CustomLoad(olc::utils::datafile& df) = 0;
};

struct sLine : public sShape
{
	sLine() { nMaxNodes = 2; vecNodes.reserve(nMaxNodes); }
	void DrawYourself(olc::TransformedView* tv) override
	{
		tv->DrawLine(vecNodes[0].pos, vecNodes[1].pos, col);
	}
protected:
	void CustomSave(olc::utils::datafile& df) override { df["shape"].SetString("line"); }
	void CustomLoad(olc::utils::datafile& df) override {}
};

struct sBox : public sShape
{
	sBox() { nMaxNodes = 2; vecNodes.reserve(nMaxNodes); }
	void DrawYourself(olc::TransformedView* tv) override
	{
		tv->DrawRect(vecNodes[0].pos, vecNodes[1].pos - vecNodes[0].pos, col);
	}
protected:
	void CustomSave(olc::utils::datafile& df) override { df["shape"].SetString("box"); }
	void CustomLoad(olc::utils::datafile& df) override {}
};

struct sCircle : public sShape
{
	sCircle() { nMaxNodes = 2; vecNodes.reserve(nMaxNodes); }
	void DrawYourself(olc::TransformedView* tv) override
	{
		float r = (vecNodes[0].pos - vecNodes[1].pos).mag();
		tv->DrawLine(vecNodes[0].pos, vecNodes[1].pos, col, 0xFF00FF00);
		tv->DrawCircle(vecNodes[0].pos, r, col);
	}
protected:
	void CustomSave(olc::utils::datafile& df) override { df["shape"].SetString("circle"); }
	void CustomLoad(olc::utils::datafile& df) override {}
};

struct sCurve : public sShape
{
	sCurve() { nMaxNodes = 3; vecNodes.reserve(nMaxNodes); }
	void DrawYourself(olc::TransformedView* tv) override
	{
		if (vecNodes.size() < 3)
			tv->DrawLine(vecNodes[0].pos, vecNodes[1].pos, col, 0xFF00FF00);

		if (vecNodes.size() == 3)
		{
			tv->DrawLine(vecNodes[0].pos, vecNodes[1].pos, col, 0xFF00FF00);
			tv->DrawLine(vecNodes[1].pos, vecNodes[2].pos, col, 0xFF00FF00);
			olc::vf2d op = vecNodes[0].pos;
			for (float t = 0.0f; t < 1.0f; t += 0.01f)
			{
				olc::vf2d np = (1 - t) * (1 - t) * vecNodes[0].pos + 2 * (1 - t) * t * vecNodes[1].pos + t * t * vecNodes[2].pos;
				tv->DrawLine(op, np, col);
				op = np;
			}
		}
	}
protected:
	void CustomSave(olc::utils::datafile& df) override { df["shape"].SetString("curve"); }
	void CustomLoad(olc::utils::datafile& df) override {}
};

class Polymorphism : public olc::PixelGameEngine
{
public:
	Polymorphism() { sAppName = "Polymorphism 1.5"; }

private:
	float fGrid = 1.0f;
	olc::TransformedView tv;

	std::shared_ptr<sShape> tempShape;
	std::vector<std::shared_ptr<sShape>> vShapes;
	sNode* selectedNode = nullptr;
	olc::vf2d vCursor = { 0.0f, 0.0f };

public:
	bool OnUserCreate() override
	{
		tv.Initialise({ ScreenWidth(), ScreenHeight() });
		tv.SetWorldScale({ 10.0f, 10.0f });
		tv.SetWorldOffset({ (float)(-ScreenWidth() / 2) / 10.0f, (float)(-ScreenHeight() / 2) / 10.0f });
		return true;
	}

	bool OnUserUpdate(float fElapsedTime) override
	{
		tv.HandlePanAndZoom(2, 0.1f, true, true);
		vCursor = tv.ScreenToWorld({ (float)GetMouseX(), (float)GetMouseY() }).floor();

		if (GetKey(olc::Key::O).bPressed) LoadFile("CAD scene.txt");
		if (GetKey(olc::Key::P).bPressed) SaveFile("CAD scene.txt");

		if (GetKey(olc::Key::L).bPressed) { tempShape = std::make_shared<sLine>(); selectedNode = tempShape->GetNextNode(vCursor); selectedNode = tempShape->GetNextNode(vCursor); }
		if (GetKey(olc::Key::B).bPressed) { tempShape = std::make_shared<sBox>(); selectedNode = tempShape->GetNextNode(vCursor); selectedNode = tempShape->GetNextNode(vCursor); }
		if (GetKey(olc::Key::C).bPressed) { tempShape = std::make_shared<sCircle>(); selectedNode = tempShape->GetNextNode(vCursor); selectedNode = tempShape->GetNextNode(vCursor); }
		if (GetKey(olc::Key::S).bPressed) { tempShape = std::make_shared<sCurve>(); selectedNode = tempShape->GetNextNode(vCursor); selectedNode = tempShape->GetNextNode(vCursor); }

		if (GetKey(olc::Key::M).bPressed)
		{
			selectedNode = nullptr;
			for (auto& shape : vShapes)
			{
				selectedNode = shape->HitNode(vCursor);
				if (selectedNode) break;
			}
		}

		if (selectedNode) selectedNode->pos = vCursor;

		if (GetMouse(0).bReleased)
		{
			if (tempShape)
			{
				selectedNode = tempShape->GetNextNode(vCursor);
				if (!selectedNode)
				{
					tempShape->col = olc::WHITE;
					vShapes.push_back(tempShape);
					tempShape.reset();
				}
			}
			else selectedNode = nullptr;
		}

		Clear(olc::VERY_DARK_BLUE);

		auto tl = tv.GetWorldTL().floor();
		auto br = tv.GetWorldBR().ceil();
		for (float x = tl.x; x < br.x; x += fGrid)
			for (float y = tl.y; y < br.y; y += fGrid)
				tv.Draw({ x, y }, olc::BLUE);

		tv.DrawLine({ 0.0f, tl.y }, { 0.0f, br.y }, olc::GREY, 0xF0F0F0F0);
		tv.DrawLine({ tl.x, 0.0f }, { br.x, 0.0f }, olc::GREY, 0xF0F0F0F0);

		for (auto& shape : vShapes)
		{
			shape->DrawYourself(&tv);
			shape->DrawNodes(&tv);
		}

		if (tempShape)
		{
			tempShape->DrawYourself(&tv);
			tempShape->DrawNodes(&tv);
		}

		tv.DrawCircle(vCursor, tv.ScaleToWorld({ 3.0f, 3.0f }).x, olc::YELLOW);

		DrawString(10, 10, "X=" + std::to_string(vCursor.x) + ", Y=" + std::to_string(vCursor.y), olc::YELLOW, 2);
		DrawString(10, 30, "Press& Hold middle mouse button to PAN", olc::WHITE, 2);
		DrawString(10, 50, "Use Scroll wheel(or Q & A) to zoom in & out", olc::CYAN, 2);
		DrawString(10, 70, "Press L to start drawing a line", olc::WHITE, 2);
		DrawString(10, 90, "Press C to start drawing a circle", olc::WHITE, 2);
		DrawString(10, 110, "Press B to start drawing a box", olc::WHITE, 2);
		DrawString(10, 130, "Press S to start drawing a curve", olc::WHITE, 2);
		DrawString(10, 150, "Press M to move node under cursor", olc::WHITE, 2);
		DrawString(10, 170, "Press O to open the scene", olc::BLUE, 2);
		DrawString(10, 190, "Press P to save", olc::BLUE, 2);
		return true;
	}

	void SaveFile(const std::string& filename)
	{
		olc::utils::datafile df;
		auto& root = df["OLC-CAD"];
		root["shape_count"].SetInt((int)vShapes.size());
		root["view"]["offset"].SetReal(tv.GetWorldOffset().x, 0);
		root["view"]["offset"].SetReal(tv.GetWorldOffset().y, 1);
		root["view"]["scale"].SetReal(tv.GetWorldScale().x, 0);
		root["view"]["scale"].SetReal(tv.GetWorldScale().y, 1);

		for (size_t i = 0; i < vShapes.size(); i++)
			vShapes[i]->Save(root.GetIndexedProperty("shape", i));

		olc::utils::datafile::Write(df, filename);
	}

	void LoadFile(const std::string& filename)
	{
		vShapes.clear();
		tempShape.reset();
		selectedNode = nullptr;

		olc::utils::datafile df;
		olc::utils::datafile::Read(df, filename);

		olc::vf2d vOffset;
		vOffset.x = df.GetProperty("OLC-CAD.view.offset").GetReal(0);
		vOffset.y = df.GetProperty("OLC-CAD.view.offset").GetReal(1);
		tv.SetWorldOffset(vOffset);

		olc::vf2d vScale;
		vScale.x = df.GetProperty("OLC-CAD.view.scale").GetReal(0);
		vScale.y = df.GetProperty("OLC-CAD.view.scale").GetReal(1);
		tv.SetWorldScale(vScale);

		size_t nShapes = df.GetProperty("OLC-CAD.shape_count").GetInt();
		vShapes.resize(nShapes);

		for (size_t idx = 0; idx < nShapes; idx++)
		{
			auto& shape = df.GetIndexedProperty("OLC-CAD.shape", idx);
			std::string sType = shape["custom"]["shape"].GetString();

			if (sType == "line") vShapes[idx] = std::make_shared<sLine>();
			if (sType == "box") vShapes[idx] = std::make_shared<sBox>();
			if (sType == "circle") vShapes[idx] = std::make_shared<sCircle>();
			if (sType == "curve") vShapes[idx] = std::make_shared<sCurve>();

			if (vShapes[idx]) vShapes[idx]->Load(shape);
		}
	}
};

int main()
{
	Polymorphism demo;
	if (demo.Construct(1300, 600, 1, 1, false))
		demo.Start();
	return 0;
}
